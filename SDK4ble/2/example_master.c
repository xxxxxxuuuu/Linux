/**
 * BLE AOC 库示例 - 主机模式
 * 
 * 编译: gcc -o example_master example_master.c -L. -lble_aoc -Wl,-rpath,.
 * 运行: sudo ./example_master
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
static void on_connect(int connected, const char *addr)
{
    if (connected) {
        printf("[回调] 已连接到设备: %s\n", addr);
    } else {
        printf("[回调] 连接已断开\n");
        running = 0;
    }
}

/* 数据接收回调 */
static void on_receive(const uint8_t *data, int len)
{
    printf("[回调] 收到数据 (%d字节): ", len);
    for (int i = 0; i < len; i++) {
        printf("%02X ", data[i]);
    }
    printf("\n");
    
    /* 尝试解包协议数据 */
    ble_aoc_message_t msg;
    if (ble_aoc_unpack(data, len, &msg) == BLE_AOC_SUCCESS) {
        printf("[协议] 消息ID: 0x%04X (%s)\n", msg.header.msg_id, ble_aoc_msg_name(msg.header.msg_id));
        printf("[协议] 时间: 20%02d-%02d-%02d %02d:%02d:%02d\n",
               msg.header.year, msg.header.month, msg.header.day,
               msg.header.hour, msg.header.minute, msg.header.second);
        printf("[协议] 流水号: %d\n", msg.header.seq_num);
        if (msg.body_len > 0) {
            printf("[协议] 消息体 (%d字节): ", msg.body_len);
            for (int i = 0; i < msg.body_len; i++) {
                printf("%02X ", msg.body[i]);
            }
            printf("\n");
        }
    }
}

int main(int argc, char *argv[])
{
    char target_mac[18] = {0};
    int ret;
    
    printf("========================================\n");
    printf("BLE AOC 库示例 - 主机模式\n");
    printf("========================================\n\n");
    
    /* 获取目标MAC地址 */
    if (argc > 1) {
        strncpy(target_mac, argv[1], sizeof(target_mac) - 1);
    } else {
        printf("请输入从机MAC地址 (格式 XX:XX:XX:XX:XX:XX): ");
        if (fgets(target_mac, sizeof(target_mac), stdin) == NULL) {
            return 1;
        }
        target_mac[strcspn(target_mac, "\n")] = '\0';
    }
    
    /* 设置信号处理 */
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    /* 开启调试输出 */
    ble_aoc_set_debug(1);
    
    /* 配置连接 */
    ble_aoc_config_t config = {
        .mode = BLE_AOC_MODE_MASTER,
        .service_uuid = 0xFFE0,
        .char_uuid = 0xFFE1,
        .timeout_ms = 10000
    };
    snprintf(config.target_mac, sizeof(config.target_mac), "%s", target_mac);
    
    printf("\n正在连接 %s ...\n", target_mac);
    
    /* 建立连接 */
    ret = ble_aoc_connect(&config, on_connect, on_receive);
    if (ret != BLE_AOC_SUCCESS) {
        printf("连接失败: %s (错误码: %d)\n", ble_aoc_strerror(ret), ret);
        return 1;
    }
    
    printf("\n========================================\n");
    printf("连接成功! MTU: %d\n", ble_aoc_get_mtu());
    printf("输入文字并回车发送，输入 'q' 退出\n");
    printf("========================================\n\n");
    
    /* 主循环 */
    char input[256];
    while (running) {
        /* 处理BLE事件 */
        ble_aoc_process_events(100);
        
        /* 检查标准输入 */
        fd_set readfds;
        struct timeval tv = {0, 0};
        FD_ZERO(&readfds);
        FD_SET(STDIN_FILENO, &readfds);
        
        if (select(STDIN_FILENO + 1, &readfds, NULL, NULL, &tv) > 0) {
            if (fgets(input, sizeof(input), stdin) != NULL) {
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
            }
        }
    }
    
    /* 断开连接 */
    ble_aoc_disconnect();
    printf("程序结束\n");
    
    return 0;
}
