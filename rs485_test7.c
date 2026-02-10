/*
 * RS485 精确5ms周期通讯程序 (改进版)
 * 功能: 详细日志 + CPU占用监控 + 更稳定的定时
 * 编译: gcc -O2 -pthread -o rs485_5ms rs485_5ms.c -lrt
 */

#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <errno.h>
#include <signal.h>
#include <pthread.h>
#include <sched.h>
#include <sys/ioctl.h>
#include <sys/timerfd.h>
#include <sys/resource.h>
#include <time.h>

 /*============================================================================
  * 配置参数
  *============================================================================*/
#define BAUDRATE        1000000
#define PERIOD_US       5000        /* 周期: 5000μs = 5ms */
#define TX_SIZE         93
#define RX_SIZE         120
#define LOG_QUEUE_SIZE  2048        /* 日志队列大小 */

  /*============================================================================
   * 数据模式表
   *============================================================================*/
static const uint8_t PATTERN_TABLE[] = {
    0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80,
    0x90, 0xA0, 0xB0, 0xC0, 0xD0, 0xE0, 0x00
};
#define PATTERN_COUNT   15

/*============================================================================
 * 日志条目结构 (包含发送和接收数据)
 *============================================================================*/
typedef struct {
    uint32_t round;             /* 轮次 */
    uint32_t tx_len;            /* 发送字节数 */
    uint32_t rx_len;            /* 接收字节数 */
    uint32_t elapsed_us;        /* 耗时(微秒) */
    uint64_t timestamp_us;      /* 时间戳(微秒) */
    uint8_t  tx_data[TX_SIZE];  /* 发送数据 */
    uint8_t  rx_data[RX_SIZE];  /* 接收数据 */
    bool     success;           /* 是否成功 */
    bool     timeout;           /* 是否超时 */
    uint32_t missed_periods;    /* 错过的周期数 */
} log_entry_t;

/*============================================================================
 * 无锁环形队列 (单生产者单消费者)
 *============================================================================*/
typedef struct {
    log_entry_t entries[LOG_QUEUE_SIZE];
    volatile uint32_t head;
    volatile uint32_t tail;
} log_queue_t;

static log_queue_t g_log_queue;

static inline bool queue_push(log_queue_t* q, const log_entry_t* entry) {
    uint32_t next = (q->head + 1) % LOG_QUEUE_SIZE;
    if (next == q->tail) return false;
    q->entries[q->head] = *entry;
    __sync_synchronize();
    q->head = next;
    return true;
}

static inline bool queue_pop(log_queue_t* q, log_entry_t* entry) {
    if (q->tail == q->head) return false;
    *entry = q->entries[q->tail];
    __sync_synchronize();
    q->tail = (q->tail + 1) % LOG_QUEUE_SIZE;
    return true;
}

static inline uint32_t queue_count(log_queue_t* q) {
    int32_t count = q->head - q->tail;
    if (count < 0) count += LOG_QUEUE_SIZE;
    return (uint32_t)count;
}

/*============================================================================
 * 全局变量
 *============================================================================*/
static volatile bool g_running = true;
static FILE* g_log_file = NULL;
static uint64_t g_start_time = 0;

/* 统计 */
static uint32_t g_total = 0;
static uint32_t g_success = 0;
static uint32_t g_timeout = 0;
static uint32_t g_partial = 0;
static uint32_t g_missed = 0;
static uint32_t g_queue_full = 0;

/*============================================================================
 * 信号处理
 *============================================================================*/
void signal_handler(int sig) {
    (void)sig;
    g_running = false;
}

/*============================================================================
 * 获取当前时间(微秒)
 *============================================================================*/
static inline uint64_t now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000ULL + t.tv_nsec / 1000;
}

/*============================================================================
 * CRC16
 *============================================================================*/
static uint16_t crc16(const uint8_t* data, uint16_t length) {
    uint16_t crc = 0xFFFF;
    for (uint16_t i = 0; i < length; i++) {
        crc ^= data[i];
        for (int j = 0; j < 8; j++) {
            if (crc & 0x0001) {
                crc = (crc >> 1) ^ 0xA001;
            }
            else {
                crc >>= 1;
            }
        }
    }
    return crc;
}

/*============================================================================
 * 波特率转换
 *============================================================================*/
static speed_t baudrate_to_speed(int baud) {
    switch (baud) {
    case 115200:  return B115200;
    case 230400:  return B230400;
    case 460800:  return B460800;
    case 500000:  return B500000;
    case 921600:  return B921600;
    case 1000000: return B1000000;
    case 2000000: return B2000000;
    case 3000000: return B3000000;
    default:      return B0;
    }
}

/*============================================================================
 * 串口初始化
 *============================================================================*/
static int serial_open(const char* dev, int baudrate) {
    int fd = open(dev, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) {
        perror("打开串口失败");
        return -1;
    }

    speed_t speed = baudrate_to_speed(baudrate);
    if (speed == B0) {
        fprintf(stderr, "不支持的波特率: %d\n", baudrate);
        close(fd);
        return -1;
    }

    struct termios tty;
    memset(&tty, 0, sizeof(tty));
    tcgetattr(fd, &tty);

    cfsetispeed(&tty, speed);
    cfsetospeed(&tty, speed);

    tty.c_cflag &= ~CSIZE;
    tty.c_cflag |= CS8;
    tty.c_cflag &= ~PARENB;
    tty.c_cflag &= ~CSTOPB;
    tty.c_cflag &= ~CRTSCTS;
    tty.c_cflag |= CREAD | CLOCAL;

    tty.c_iflag &= ~(IXON | IXOFF | IXANY);
    tty.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL);
    tty.c_oflag &= ~OPOST;
    tty.c_lflag &= ~(ECHO | ECHOE | ECHONL | ICANON | ISIG | IEXTEN);

    tty.c_cc[VMIN] = 0;
    tty.c_cc[VTIME] = 0;

    tcsetattr(fd, TCSANOW, &tty);
    tcflush(fd, TCIOFLUSH);

    return fd;
}

/*============================================================================
 * 构建数据包
 *============================================================================*/
static void build_packet(uint8_t* buf, int pattern_index) {
    memset(buf, 0x00, TX_SIZE);

    buf[0] = 0x00; buf[1] = 0x10; buf[2] = 0x00; buf[3] = 0x30;
    buf[4] = 0x00; buf[5] = 0x2A; buf[6] = 0x54; buf[7] = 0x00;
    buf[8] = 0x00;

    uint8_t val = PATTERN_TABLE[pattern_index % PATTERN_COUNT];
    buf[9] = val; buf[10] = val;
    buf[37] = val; buf[38] = val;
    buf[65] = val; buf[66] = val;

    uint16_t crc = crc16(buf, 91);
    buf[91] = crc & 0xFF;
    buf[92] = (crc >> 8) & 0xFF;
}

/*============================================================================
 * 格式化数据为十六进制字符串
 *============================================================================*/
static void format_hex(char* out, const uint8_t* data, int len, int max_show) {
    int show = (len > max_show) ? max_show : len;
    char* p = out;

    for (int i = 0; i < show; i++) {
        p += sprintf(p, "%02X ", data[i]);
    }

    if (len > max_show) {
        sprintf(p, "... (+%d)", len - max_show);
    }
}

/*============================================================================
 * 日志线程
 *============================================================================*/
void* log_thread_func(void* arg) {
    (void)arg;
    log_entry_t entry;
    char tx_hex[TX_SIZE * 3 + 20];
    char rx_hex[RX_SIZE * 3 + 20];

    while (g_running || queue_count(&g_log_queue) > 0) {
        if (queue_pop(&g_log_queue, &entry)) {
            /* 更新统计 */
            g_total++;
            if (entry.success) {
                g_success++;
            }
            else if (entry.timeout) {
                g_timeout++;
            }
            else {
                g_partial++;
            }
            g_missed += entry.missed_periods;

            /* 格式化数据 */
            format_hex(tx_hex, entry.tx_data, entry.tx_len, 16);
            if (entry.rx_len > 0) {
                format_hex(rx_hex, entry.rx_data, entry.rx_len, 16);
            }
            else {
                strcpy(rx_hex, "(无)");
            }

            /* 打印到终端 */
            printf("────────────────────────────────────────\n");
            printf("[%06u] %s  耗时: %u μs\n",
                entry.round,
                entry.success ? "✓成功" : (entry.timeout ? "✗超时" : "⚠部分"),
                entry.elapsed_us);

            if (entry.missed_periods > 0) {
                printf("  ⚠ 错过 %u 个周期!\n", entry.missed_periods);
            }

            printf("  TX(%2u): %s\n", entry.tx_len, tx_hex);
            printf("  RX(%3u): %s\n", entry.rx_len, rx_hex);

            /* 写入日志文件 */
            if (g_log_file) {
                /* 时间戳 */
                uint64_t rel_time = entry.timestamp_us - g_start_time;
                fprintf(g_log_file,
                    "================================================================================\n");
                fprintf(g_log_file,
                    "Round: %06u | Time: %lu.%03lu ms | Elapsed: %u μs | Status: %s\n",
                    entry.round,
                    (unsigned long)(rel_time / 1000),
                    (unsigned long)(rel_time % 1000),
                    entry.elapsed_us,
                    entry.success ? "SUCCESS" : (entry.timeout ? "TIMEOUT" : "PARTIAL"));

                if (entry.missed_periods > 0) {
                    fprintf(g_log_file, "WARNING: Missed %u periods!\n", entry.missed_periods);
                }

                /* 发送数据 (完整) */
                fprintf(g_log_file, "TX [%u bytes]:\n  ", entry.tx_len);
                for (uint32_t i = 0; i < entry.tx_len; i++) {
                    fprintf(g_log_file, "%02X ", entry.tx_data[i]);
                    if ((i + 1) % 16 == 0 && i + 1 < entry.tx_len) {
                        fprintf(g_log_file, "\n  ");
                    }
                }
                fprintf(g_log_file, "\n");

                /* 接收数据 (完整) */
                fprintf(g_log_file, "RX [%u bytes]:\n  ", entry.rx_len);
                if (entry.rx_len > 0) {
                    for (uint32_t i = 0; i < entry.rx_len; i++) {
                        fprintf(g_log_file, "%02X ", entry.rx_data[i]);
                        if ((i + 1) % 16 == 0 && i + 1 < entry.rx_len) {
                            fprintf(g_log_file, "\n  ");
                        }
                    }
                }
                else {
                    fprintf(g_log_file, "(none)");
                }
                fprintf(g_log_file, "\n\n");

                fflush(g_log_file);
            }
        }
        else {
            usleep(500);  /* 队列空，休眠 */
        }
    }

    return NULL;
}

/*============================================================================
 * 设置实时优先级 (可选，需要 root)
 *============================================================================*/
static void set_realtime_priority(void) {
    struct sched_param param;
    param.sched_priority = sched_get_priority_max(SCHED_FIFO) - 10;

    if (sched_setscheduler(0, SCHED_FIFO, &param) < 0) {
        printf("⚠ 无法设置实时优先级 (需要root): %s\n", strerror(errno));
        printf("  建议: sudo ./程序名 或添加 CAP_SYS_NICE 权限\n");
    }
    else {
        printf("✓ 已设置实时优先级: SCHED_FIFO, priority=%d\n", param.sched_priority);
    }
}

/*============================================================================
 * 主通讯循环
 *============================================================================*/
void comm_loop(int fd, int max_rounds) {
    uint8_t tx[TX_SIZE];
    uint8_t rx[RX_SIZE + 64];

    /* 创建周期定时器 */
    int tfd = timerfd_create(CLOCK_MONOTONIC, 0);
    if (tfd < 0) {
        perror("timerfd_create 失败");
        return;
    }

    struct itimerspec its;
    its.it_value.tv_sec = 0;
    its.it_value.tv_nsec = PERIOD_US * 1000;
    its.it_interval.tv_sec = 0;
    its.it_interval.tv_nsec = PERIOD_US * 1000;

    if (timerfd_settime(tfd, 0, &its, NULL) < 0) {
        perror("timerfd_settime 失败");
        close(tfd);
        return;
    }

    int round = 0;
    int maxfd = (fd > tfd) ? fd : tfd;

    g_start_time = now_us();
    printf("\n开始通讯，周期 %d μs，按 Ctrl+C 停止\n", PERIOD_US);
    printf("────────────────────────────────────────\n\n");

    while (g_running && (max_rounds <= 0 || round < max_rounds)) {
        /* 等待定时器 */
        uint64_t expirations;
        ssize_t s = read(tfd, &expirations, sizeof(expirations));
        if (s != sizeof(expirations)) {
            if (errno == EINTR) continue;
            break;
        }

        uint64_t t0 = now_us();
        uint32_t missed = (expirations > 1) ? (expirations - 1) : 0;

        /* 清空接收缓冲 */
        tcflush(fd, TCIFLUSH);

        /* 构建数据包 */
        build_packet(tx, round);

        /* 发送 */
        int sent = write(fd, tx, TX_SIZE);
        if (sent != TX_SIZE) {
            continue;
        }

        /* 等待发送完成 */
        tcdrain(fd);

        /* 接收 */
        int got = 0;
        while (got < RX_SIZE) {
            fd_set fds;
            FD_ZERO(&fds);
            FD_SET(fd, &fds);
            FD_SET(tfd, &fds);

            int ret = select(maxfd + 1, &fds, NULL, NULL, NULL);

            if (ret < 0) {
                if (errno == EINTR) continue;
                break;
            }

            if (FD_ISSET(tfd, &fds)) {
                break;  /* 周期结束 */
            }

            if (FD_ISSET(fd, &fds)) {
                int n = read(fd, rx + got, RX_SIZE - got);
                if (n > 0) {
                    got += n;
                }
                else if (n < 0 && errno != EAGAIN) {
                    break;
                }
            }
        }

        uint64_t elapsed = now_us() - t0;

        /* 构建日志条目 */
        log_entry_t entry;
        entry.round = round;
        entry.tx_len = TX_SIZE;
        entry.rx_len = got;
        entry.elapsed_us = (uint32_t)elapsed;
        entry.timestamp_us = t0;
        entry.success = (got == RX_SIZE);
        entry.timeout = (got == 0);
        entry.missed_periods = missed;

        memcpy(entry.tx_data, tx, TX_SIZE);
        if (got > 0) {
            memcpy(entry.rx_data, rx, got);
        }

        if (!queue_push(&g_log_queue, &entry)) {
            g_queue_full++;
        }

        round++;
    }

    close(tfd);
    printf("\n通讯结束，共 %d 轮\n", round);
}

/*============================================================================
 * 主程序
 *============================================================================*/
int main(int argc, char** argv) {
    if (argc < 2) {
        printf("RS485 精确5ms周期通讯程序 (改进版)\n");
        printf("=====================================\n");
        printf("用法: %s <串口> [轮数]\n", argv[0]);
        printf("示例: %s /dev/rs485_1 100\n", argv[0]);
        printf("      %s /dev/ttyCH343USB0 0    # 0=无限循环\n", argv[0]);
        printf("\n");
        printf("日志文件: rs485_log.txt (详细的发送/接收数据)\n");
        return 1;
    }

    int max_rounds = argc > 2 ? atoi(argv[2]) : 0;

    /* 信号处理 */
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    /* 初始化队列 */
    memset(&g_log_queue, 0, sizeof(g_log_queue));

    /* 打开日志文件 */
    g_log_file = fopen("rs485_log.txt", "w");
    if (g_log_file) {
        fprintf(g_log_file, "RS485 Communication Log\n");
        fprintf(g_log_file, "========================\n");
        fprintf(g_log_file, "Period: %d μs (%d ms)\n", PERIOD_US, PERIOD_US / 1000);
        fprintf(g_log_file, "Baudrate: %d\n", BAUDRATE);
        fprintf(g_log_file, "TX Size: %d bytes\n", TX_SIZE);
        fprintf(g_log_file, "RX Size: %d bytes (expected)\n\n", RX_SIZE);
    }

    /* 打开串口 */
    int fd = serial_open(argv[1], BAUDRATE);
    if (fd < 0) return 1;

    printf("串口: %s\n", argv[1]);
    printf("波特率: %d\n", BAUDRATE);
    printf("周期: %d μs (%d ms)\n", PERIOD_US, PERIOD_US / 1000);
    printf("日志: rs485_log.txt\n");

    /* 尝试设置实时优先级 */
    set_realtime_priority();

    /* 启动日志线程 */
    pthread_t log_thread;
    pthread_create(&log_thread, NULL, log_thread_func, NULL);

    /* 主通讯循环 */
    comm_loop(fd, max_rounds);

    /* 等待日志线程结束 */
    g_running = false;
    pthread_join(log_thread, NULL);

    /* 统计 */
    printf("\n========== 统计 ==========\n");
    printf("总轮数:     %u\n", g_total);
    printf("成功:       %u (%.1f%%)\n", g_success, g_total ? 100.0 * g_success / g_total : 0);
    printf("超时:       %u (%.1f%%)\n", g_timeout, g_total ? 100.0 * g_timeout / g_total : 0);
    printf("部分接收:   %u (%.1f%%)\n", g_partial, g_total ? 100.0 * g_partial / g_total : 0);
    printf("错过周期:   %u\n", g_missed);
    printf("队列溢出:   %u\n", g_queue_full);
    printf("===========================\n");

    if (g_log_file) {
        fprintf(g_log_file, "\n========== SUMMARY ==========\n");
        fprintf(g_log_file, "Total: %u\n", g_total);
        fprintf(g_log_file, "Success: %u (%.1f%%)\n", g_success, g_total ? 100.0 * g_success / g_total : 0);
        fprintf(g_log_file, "Timeout: %u (%.1f%%)\n", g_timeout, g_total ? 100.0 * g_timeout / g_total : 0);
        fprintf(g_log_file, "Partial: %u (%.1f%%)\n", g_partial, g_total ? 100.0 * g_partial / g_total : 0);
        fprintf(g_log_file, "Missed Periods: %u\n", g_missed);
        fprintf(g_log_file, "Queue Full: %u\n", g_queue_full);
        fclose(g_log_file);
    }

    close(fd);
    return 0;
}