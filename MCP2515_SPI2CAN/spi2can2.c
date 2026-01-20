/*
 * spi2can.c - CAN 总线收发工具
 * 
 * 使用方法:
 *   发送: ./spi2can can0 send 123#AABBCCDD
 *   接收一次: ./spi2can can0 recv
 *   持续接收: ./spi2can can0 recv -l
 *   持续接收并保存: ./spi2can can0 recv -l -f log.txt
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <linux/can.h>
#include <linux/can/raw.h>
#include <time.h>
#include <signal.h>

/* 全局变量，用于信号处理 */
static volatile int running = 1;

/* 信号处理函数 - 按 Ctrl+C 时退出 */
void signal_handler(int sig)
{
    running = 0;
    printf("\n正在退出...\n");
}

/* 打印使用帮助 */
void print_usage(const char *prog_name)
{
    printf("================================================\n");
    printf("CAN 总线收发工具\n");
    printf("================================================\n");
    printf("使用方法:\n");
    printf("  发送:       %s <接口> send <ID>#<数据>\n", prog_name);
    printf("  接收一次:   %s <接口> recv\n", prog_name);
    printf("  持续接收:   %s <接口> recv -l\n", prog_name);
    printf("  保存到文件: %s <接口> recv -l -f <文件名>\n", prog_name);
    printf("\n");
    printf("示例:\n");
    printf("  %s can0 send 123#DEADBEEF\n", prog_name);
    printf("  %s can0 send 7FF#1122334455667788\n", prog_name);
    printf("  %s can0 recv\n", prog_name);
    printf("  %s can0 recv -l\n", prog_name);
    printf("  %s can0 recv -l -f can_log.txt\n", prog_name);
    printf("\n");
    printf("说明:\n");
    printf("  ID:   3位十六进制 (标准帧 000-7FF)\n");
    printf("  数据: 0-16位十六进制 (0-8字节)\n");
    printf("  -l:   循环模式，按 Ctrl+C 退出\n");
    printf("  -f:   将接收数据保存到文件\n");
    printf("================================================\n");
}

/* 创建并绑定 CAN socket */
int can_socket_create(const char *ifname)
{
    int s;
    struct sockaddr_can addr;//专属于can网口的结构体
    struct ifreq ifr;

    /* 1. 创建 socket */
    s = socket(PF_CAN, SOCK_RAW, CAN_RAW);
    if (s < 0) {
        perror("创建 socket 失败");
        return -1;
    }

    /* 2. 获取接口索引 */
    strncpy(ifr.ifr_name, ifname, IFNAMSIZ - 1);
    ifr.ifr_name[IFNAMSIZ - 1] = '\0';
    
    if (ioctl(s, SIOCGIFINDEX, &ifr) < 0) {
        perror("获取接口索引失败，请检查接口名称");
        close(s);
        return -1;
    }

    /* 3. 绑定 socket 到 CAN 接口 */
    memset(&addr, 0, sizeof(addr));
    addr.can_family = AF_CAN;
    addr.can_ifindex = ifr.ifr_ifindex;

    if (bind(s, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("绑定 socket 失败");
        close(s);
        return -1;
    }

    return s;
}

/* 解析 ID#DATA 格式的字符串 */
int parse_can_frame(const char *str, struct can_frame *frame)
{
    char *hash_pos;
    char id_str[16];
    char data_str[32];
    unsigned int id;
    int data_len;
    int i;

    /* 查找 # 分隔符 */
    hash_pos = strchr(str, '#');
    if (hash_pos == NULL) {
        printf("错误: 格式应为 ID#DATA (例如 123#AABBCCDD)\n");
        return -1;
    }

    /* 分离 ID 和数据 */
    int id_len = hash_pos - str;
    if (id_len > 3 || id_len < 1) {
        printf("错误: ID 必须是 1-3 位十六进制 (000-7FF)\n");
        return -1;
    }

    strncpy(id_str, str, id_len);
    id_str[id_len] = '\0';
    strcpy(data_str, hash_pos + 1);

    /* 解析 ID */
    if (sscanf(id_str, "%x", &id) != 1) {
        printf("错误: 无效的 ID '%s'\n", id_str);
        return -1;
    }
    if (id > 0x7FF) {
        printf("错误: 标准帧 ID 范围是 000-7FF\n");
        return -1;
    }

    /* 解析数据 */
    data_len = strlen(data_str);
    if (data_len % 2 != 0) {
        printf("错误: 数据必须是偶数个十六进制字符\n");
        return -1;
    }
    if (data_len > 16) {
        printf("错误: 数据最多 8 字节 (16个十六进制字符)\n");
        return -1;
    }

    /* 填充 CAN 帧 */
    frame->can_id = id;
    frame->can_dlc = data_len / 2;

    for (i = 0; i < frame->can_dlc; i++) {
        char byte_str[3] = {data_str[i*2], data_str[i*2+1], '\0'};
        unsigned int byte_val;
        if (sscanf(byte_str, "%x", &byte_val) != 1) {
            printf("错误: 无效的十六进制字符 '%s'\n", byte_str);
            return -1;
        }
        frame->data[i] = (unsigned char)byte_val;
    }

    return 0;
}

/* 打印 CAN 帧 */
void print_can_frame(const struct can_frame *frame, FILE *fp)
{
    int i;
    time_t now;
    struct tm *tm_info;
    char time_str[32];

    /* 获取当前时间 */
    time(&now);
    tm_info = localtime(&now);
    strftime(time_str, sizeof(time_str), "%H:%M:%S", tm_info);

    /* 格式化输出 */
    fprintf(fp, "[%s] ID=0x%03X DLC=%d Data=", 
            time_str, frame->can_id, frame->can_dlc);
    
    for (i = 0; i < frame->can_dlc; i++) {
        fprintf(fp, "%02X ", frame->data[i]);
    }
    fprintf(fp, "\n");
    
    /* 如果是文件，同时刷新缓冲区 */
    fflush(fp);
}

/* 发送 CAN 帧 */
int can_send(const char *ifname, const char *frame_str)
{
    int s;
    struct can_frame frame;
    int nbytes;

    /* 解析帧数据 */
    if (parse_can_frame(frame_str, &frame) < 0) {
        return -1;
    }

    /* 创建 socket */
    s = can_socket_create(ifname);
    if (s < 0) {
        return -1;
    }

    /* 发送 */
    nbytes = write(s, &frame, sizeof(frame));
    if (nbytes != sizeof(frame)) {
        perror("发送失败");
        close(s);
        return -1;
    }

    /* 打印成功信息 */
    printf("========================================\n");
    printf("发送成功! (Send Successfully)\n");
    printf("========================================\n");
    printf("接口: %s\n", ifname);
    print_can_frame(&frame, stdout);
    printf("========================================\n");

    close(s);
    return 0;
}

/* 接收 CAN 帧 */
int can_recv(const char *ifname, int loop_mode, const char *log_file)
{
    int s;
    struct can_frame frame;
    int nbytes;
    FILE *fp = NULL;
    int count = 0;

    /* 创建 socket */
    s = can_socket_create(ifname);
    if (s < 0) {
        return -1;
    }
    /* 设置接收超时，这样 Ctrl+C 可以正常退出 */
    struct timeval tv;
    tv.tv_sec = 1;   /* 1 秒超时 */
    tv.tv_usec = 0;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    /* 如果指定了日志文件，打开它 */
    if (log_file != NULL) {
        fp = fopen(log_file, "a");  /* 追加模式 */
        if (fp == NULL) {
            perror("打开日志文件失败");
            close(s);
            return -1;
        }
        printf("日志将保存到: %s\n", log_file);
    }

    /* 设置信号处理 */
    signal(SIGINT, signal_handler);

    /* 打印提示 */
    printf("========================================\n");
    printf("等待接收 CAN 数据... (Waiting for message)\n");
    printf("接口: %s\n", ifname);
    printf("模式: %s\n", loop_mode ? "持续接收 (Ctrl+C 退出)" : "接收一次");
    printf("========================================\n");

    /* 接收循环 */
    do {
        nbytes = read(s, &frame, sizeof(frame));
        
        if (nbytes < 0) {
            continue;
        }

        if (nbytes < (int)sizeof(struct can_frame)) {
            printf("警告: 接收到不完整的帧\n");
            continue;
        }

        count++;

        /* 打印到终端 */
        printf("[#%d] ", count);
        print_can_frame(&frame, stdout);

        /* 如果有日志文件，也写入文件 */
        if (fp != NULL) {
            fprintf(fp, "[#%d] ", count);
            print_can_frame(&frame, fp);
        }

    } while (loop_mode && running);

    /* 清理 */
    printf("========================================\n");
    printf("接收结束，共收到 %d 帧数据\n", count);
    printf("========================================\n");

    if (fp != NULL) {
        fclose(fp);
    }
    close(s);

    return 0;
}

/* 主函数 */
int main(int argc, char *argv[])
{
    const char *ifname;
    const char *command;
    int loop_mode = 0;
    const char *log_file = NULL;

    /* 参数检查 */
    if (argc < 3) {
        print_usage(argv[0]);
        return 1;
    }

    ifname = argv[1];   /* 接口名，如 can0 */
    command = argv[2];  /* 命令：send 或 recv */

    /* 发送命令 */
    if (strcmp(command, "send") == 0) {
        if (argc < 4) {
            printf("错误: send 命令需要指定数据\n");
            printf("用法: %s %s send <ID>#<DATA>\n", argv[0], ifname);
            printf("示例: %s %s send 123#AABBCCDD\n", argv[0], ifname);
            return 1;
        }
        return can_send(ifname, argv[3]);
    }

    /* 接收命令 */
    if (strcmp(command, "recv") == 0) {
        /* 解析选项 */
        int i;
        for (i = 3; i < argc; i++) {
            if (strcmp(argv[i], "-l") == 0) {
                loop_mode = 1;
            } else if (strcmp(argv[i], "-f") == 0) {
                if (i + 1 < argc) {
                    log_file = argv[++i];
                } else {
                    printf("错误: -f 选项需要指定文件名\n");
                    return 1;
                }
            } else {
                printf("错误: 未知选项 '%s'\n", argv[i]);
                return 1;
            }
        }
        return can_recv(ifname, loop_mode, log_file);
    }

    /* 未知命令 */
    printf("错误: 未知命令 '%s'\n", command);
    print_usage(argv[0]);
    return 1;
}
