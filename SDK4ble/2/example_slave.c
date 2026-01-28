/**
 * BLE AOC 库示例 - 从机模式
 * 
 * 编译: gcc -o example_slave example_slave.c -L. -lble_aoc -Wl,-rpath,.
 * 运行: sudo ./example_slave
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include "ble_aoc.h"

static volatile int running = 1;

/* 信号处理 */
static void signal_handler(int sig)
{
    (void)sig;
    printf("\n正在停止...\n");
    running = 0;
}

/* 连接状态回调 */
static void on_connect(int connected, const char *addr)//为什么能对应到头文件中的回调函数，因为类型和返回值都是一样的所以能直接对应
{
    if (connected) {
        printf("[回调] 主机已连接: %s\n", addr);
    } else {
        printf("[回调] 主机已断开\n");
        running = 0;
    }
}

/* 数据接收回调 */
static void on_receive(const uint8_t *data, int len)
{
    printf("[回调] 收到主机数据 (%d字节): ", len);
    
    /* 尝试打印为字符串 */
    int printable = 1;
    for (int i = 0; i < len; i++) {
        if (data[i] < 32 || data[i] > 126) {
            if (data[i] != '\r' && data[i] != '\n') {
                printable = 0;
                break;
            }
        }
    }
    
    if (printable) {
        printf("%.*s\n", len, data);
    } else {
        for (int i = 0; i < len; i++) {
            printf("%02X ", data[i]);
        }
        printf("\n");
    }
    
    /* 尝试解包协议数据 */
    ble_aoc_message_t msg;
    if (ble_aoc_unpack(data, len, &msg) == BLE_AOC_SUCCESS) {
        printf("[协议] 消息ID: 0x%04X (%s)\n", msg.header.msg_id, ble_aoc_msg_name(msg.header.msg_id));
        printf("[协议] 时间: 20%02d-%02d-%02d %02d:%02d:%02d\n",
               msg.header.year, msg.header.month, msg.header.day,
               msg.header.hour, msg.header.minute, msg.header.second);
        printf("[协议] 流水号: %d\n", msg.header.seq_num);
    }
}

int main(void)
{
    int ret;
    
    printf("========================================\n");
    printf("BLE AOC 库示例 - 从机模式\n");
    printf("========================================\n\n");
    
    /* 设置信号处理 */
    signal(SIGINT, signal_handler);//1.先设置信号处理，如果看到这两个就可以杀死循环
    signal(SIGTERM, signal_handler);
    
    /* 开启调试输出 */
    ble_aoc_set_debug(1);//可以不写？
    
    /* 配置连接 */
    ble_aoc_config_t config = {
        .mode = BLE_AOC_MODE_SLAVE,//指定初始化器，不用管空的地方，也不用管顺序第二步配置连接结构体，主从一样
        .device_name = "BLE-AOC-DEMO",
        .service_uuid = 0xFFE0,
        .char_uuid = 0xFFE1,
        .timeout_ms = 60000  /* 等待60秒 */
    };
    
    printf("服务UUID: 0x%04X\n", config.service_uuid);
    printf("特征值UUID: 0x%04X\n", config.char_uuid);
    printf("设备名称: %s\n", config.device_name);
    printf("\n等待主机连接...\n\n");
    
    /* 建立连接 (会等待主机连接) */
    ret = ble_aoc_connect(&config, on_connect, on_receive);//不带括号的函数就是传地址，第三步。连接，只要知道连接之后回调的是哪两个就行了

    if (ret != BLE_AOC_SUCCESS) {
        printf("连接失败: %s (错误码: %d)\n", ble_aoc_strerror(ret), ret);
        return 1;
    }
    
    printf("\n========================================\n");
    printf("主机已连接! MTU: %d\n", ble_aoc_get_mtu());
    printf("输入文字并回车发送，输入 'q' 退出\n");
    printf("========================================\n\n");
    
    /* 主循环 */
    char input[256];
    while (running) {
        /* 异步通讯逻辑 */
        ble_aoc_process_events(100);
        
        /* 检查连接状态 */
        if (!ble_aoc_is_connected()) {
            printf("连接已断开\n");
            break;
        }
        
        /* 检查标准输入 */
        fd_set readfds;
        struct timeval tv = {0, 0};
        FD_ZERO(&readfds);
        FD_SET(STDIN_FILENO, &readfds);
        if (select(STDIN_FILENO + 1, &readfds, NULL, NULL, &tv) > 0) {
            if (fgets(input, sizeof(input), stdin) != NULL)
            {
                int len = strlen(input);
                if (len > 0 && input[len-1] == '\n') {
                    input[len-1] = '\0';
                    len--;
                }
                if (len > 0) {
                    if (strcmp(input, "q") == 0 || strcmp(input, "Q") == 0) {
                        break;
                    }
                    
                    /* 发送数据 */
                    ret = ble_aoc_send((uint8_t*)input, len);   
                    if (ret > 0) {
                        printf("[发送] %d 字节\n", ret);
                    } else {
                        printf("[错误] 发送失败: %s\n", ble_aoc_strerror(ret));
                    }
                }
            }//套路：就是为了不要在输入的时候阻塞进程
        }
    }
    
    /* 断开连接 */
    ble_aoc_disconnect();
    printf("程序结束\n");
    
    return 0;
}
