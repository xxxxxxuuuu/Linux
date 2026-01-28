/**
 * BLE AOC 库示例 - 数据打包/解包演示
 * 
 * 编译: gcc -o example_pack example_pack.c -L. -lble_aoc -Wl,-rpath,.
 * 运行: ./example_pack
 * 
 * 此示例演示ACR-VFOS协议的打包和解包功能，不需要实际的BLE连接
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ble_aoc.h"

/* 打印十六进制数据 */
static void print_hex(const char *prefix, const uint8_t *data, int len)
{
    printf("%s", prefix);
    for (int i = 0; i < len; i++) {
        printf("%02X ", data[i]);
    }
    printf("\n");
}

/* 演示打包功能 */
static void demo_pack(void)
{
    printf("\n========================================\n");
    printf("演示: 数据打包\n");
    printf("========================================\n\n");
    
    uint8_t packet[256];
    int packet_len;
    
    /* 示例1: 打包一个简单的登录消息 */
    printf("--- 示例1: 机器人登录消息 ---\n");
    uint8_t login_body[] = {0x01, 0x02, 0x03, 0x04};  /* 示例消息体 */
    
    packet_len = ble_aoc_pack(
        BLE_AOC_MSG_LOGIN,      /* 消息ID */
        1,                       /* 流水号 */
        login_body,              /* 消息体 */
        sizeof(login_body),      /* 消息体长度 */
        packet,                  /* 输出缓冲区 */
        sizeof(packet)           /* 缓冲区大小 */
    );
    
    if (packet_len > 0) {
        printf("打包成功!\n");
        printf("消息ID: 0x%04X (%s)\n", BLE_AOC_MSG_LOGIN, ble_aoc_msg_name(BLE_AOC_MSG_LOGIN));
        printf("流水号: 1\n");
        printf("消息体: ");
        for (int i = 0; i < (int)sizeof(login_body); i++) {
            printf("%02X ", login_body[i]);
        }
        printf("\n");
        print_hex("打包后数据: ", packet, packet_len);
        printf("数据长度: %d 字节\n", packet_len);
    } else {
        printf("打包失败: %s\n", ble_aoc_strerror(packet_len));
    }
    
    printf("\n");
    
    /* 示例2: 打包一个实时信息上报消息 */
    printf("--- 示例2: 实时信息上报消息 ---\n");
    uint8_t realtime_body[] = {
        0x12, 0x34,  /* 电池电量 */
        0x00, 0x64,  /* 速度 */
        0xFF, 0xFF, 0xFF, 0xFE,  /* 位置X */
        0x00, 0x00, 0x01, 0x00   /* 位置Y */
    };
    
    packet_len = ble_aoc_pack(
        BLE_AOC_MSG_REALTIME,
        100,
        realtime_body,
        sizeof(realtime_body),
        packet,
        sizeof(packet)
    );
    
    if (packet_len > 0) {
        printf("打包成功!\n");
        printf("消息ID: 0x%04X (%s)\n", BLE_AOC_MSG_REALTIME, ble_aoc_msg_name(BLE_AOC_MSG_REALTIME));
        printf("流水号: 100\n");
        print_hex("消息体: ", realtime_body, sizeof(realtime_body));
        print_hex("打包后数据: ", packet, packet_len);
        printf("数据长度: %d 字节\n", packet_len);
    } else {
        printf("打包失败: %s\n", ble_aoc_strerror(packet_len));
    }
    
    printf("\n");
    
    /* 示例3: 打包一个无消息体的消息 */
    printf("--- 示例3: 无消息体的应答消息 ---\n");
    packet_len = ble_aoc_pack(
        BLE_AOC_MSG_CTRL_ACK,
        50,
        NULL,  /* 无消息体 */
        0,
        packet,
        sizeof(packet)
    );
    
    if (packet_len > 0) {
        printf("打包成功!\n");
        printf("消息ID: 0x%04X (%s)\n", BLE_AOC_MSG_CTRL_ACK, ble_aoc_msg_name(BLE_AOC_MSG_CTRL_ACK));
        printf("流水号: 50\n");
        printf("消息体: 无\n");
        print_hex("打包后数据: ", packet, packet_len);
        printf("数据长度: %d 字节\n", packet_len);
    } else {
        printf("打包失败: %s\n", ble_aoc_strerror(packet_len));
    }
}

/* 演示解包功能 */
static void demo_unpack(void)
{
    printf("\n========================================\n");
    printf("演示: 数据解包\n");
    printf("========================================\n\n");
    
    ble_aoc_message_t msg;
    int ret;
    
    /* 示例1: 解包一个正常的协议数据 */
    printf("--- 示例1: 解包二进制协议数据 ---\n");
    /* 这是一个示例协议包，包含:
     * 0x7E - 起始标识
     * 消息头 + 消息体 + 校验码 (转义后)
     * 0x7E - 结束标识
     */
    uint8_t sample_packet1[] = {
        0x7E,                           /* 起始标识 */
        0x10, 0x02,                     /* 消息ID: 0x1002 (登录) */
        0x00, 0x04,                     /* 消息体长度: 4 */
        0x19, 0x01, 0x15, 0x0A, 0x1E, 0x00,  /* 时间戳: 2025-01-21 10:30:00 */
        0x00, 0x01,                     /* 流水号: 1 */
        0x01, 0x02, 0x03, 0x04,         /* 消息体 */
        0x10,                           /* 校验码 (示例值) */
        0x7E                            /* 结束标识 */
    };
    
    /* 先重新计算正确的校验码 */
    uint8_t checksum = 0;
    for (int i = 1; i < (int)sizeof(sample_packet1) - 2; i++) {
        checksum ^= sample_packet1[i];
    }
    sample_packet1[sizeof(sample_packet1) - 2] = checksum;
    
    print_hex("原始数据: ", sample_packet1, sizeof(sample_packet1));
    
    ret = ble_aoc_unpack(sample_packet1, sizeof(sample_packet1), &msg);
    if (ret == BLE_AOC_SUCCESS) {
        printf("解包成功!\n");
        printf("消息ID: 0x%04X (%s)\n", msg.header.msg_id, ble_aoc_msg_name(msg.header.msg_id));
        printf("消息体长度: %d (声明) / %d (实际)\n", msg.header.body_len, msg.body_len);
        printf("时间戳: 20%02d-%02d-%02d %02d:%02d:%02d\n",
               msg.header.year, msg.header.month, msg.header.day,
               msg.header.hour, msg.header.minute, msg.header.second);
        printf("流水号: %d\n", msg.header.seq_num);
        printf("校验码: 0x%02X (有效: %s)\n", msg.checksum, msg.valid ? "是" : "否");
        if (msg.body_len > 0 && msg.body) {
            print_hex("消息体: ", msg.body, msg.body_len);
        }
    } else {
        printf("解包失败: %s\n", ble_aoc_strerror(ret));
    }
    
    printf("\n");
    
    /* 示例2: 打包然后解包 (往返测试) */
    printf("--- 示例2: 往返测试 (打包->解包) ---\n");
    
    uint8_t test_body[] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE};
    uint8_t packed[256];
    
    int packed_len = ble_aoc_pack(
        BLE_AOC_MSG_COMMAND,
        12345,
        test_body,
        sizeof(test_body),
        packed,
        sizeof(packed)
    );
    
    if (packed_len > 0) {
        printf("打包完成:\n");
        printf("  原始消息体: ");
        for (int i = 0; i < (int)sizeof(test_body); i++) {
            printf("%02X ", test_body[i]);
        }
        printf("\n");
        print_hex("  打包后: ", packed, packed_len);
        
        /* 解包 */
        ret = ble_aoc_unpack(packed, packed_len, &msg);
        if (ret == BLE_AOC_SUCCESS) {
            printf("\n解包完成:\n");
            printf("  消息ID: 0x%04X (%s)\n", msg.header.msg_id, ble_aoc_msg_name(msg.header.msg_id));
            printf("  流水号: %d\n", msg.header.seq_num);
            printf("  时间戳: 20%02d-%02d-%02d %02d:%02d:%02d\n",
                   msg.header.year, msg.header.month, msg.header.day,
                   msg.header.hour, msg.header.minute, msg.header.second);
            if (msg.body_len > 0 && msg.body) {
                printf("  解包消息体: ");
                for (int i = 0; i < msg.body_len; i++) {
                    printf("%02X ", msg.body[i]);
                }
                printf("\n");
            }
            
            /* 验证 */
            if (msg.body_len == (int)sizeof(test_body) &&
                memcmp(msg.body, test_body, sizeof(test_body)) == 0) {
                printf("\n✓ 验证通过: 消息体内容一致!\n");
            } else {
                printf("\n✗ 验证失败: 消息体内容不一致!\n");
            }
        } else {
            printf("解包失败: %s\n", ble_aoc_strerror(ret));
        }
    } else {
        printf("打包失败: %s\n", ble_aoc_strerror(packed_len));
    }
    
    printf("\n");
    
    /* 示例3: 测试ASCII十六进制格式 */
    printf("--- 示例3: ASCII十六进制格式解包 ---\n");
    
    /* 先创建一个二进制包 */
    uint8_t binary_pack[64];
    int binary_len = ble_aoc_pack(BLE_AOC_MSG_REALTIME, 999, NULL, 0, binary_pack, sizeof(binary_pack));
    
    if (binary_len > 0) {
        /* 转换为ASCII十六进制格式 */
        char ascii_hex[256];
        int ascii_pos = 0;
        for (int i = 0; i < binary_len; i++) {
            ascii_pos += sprintf(&ascii_hex[ascii_pos], "%02X", binary_pack[i]);
        }
        
        printf("二进制格式 (%d字节): ", binary_len);
        for (int i = 0; i < binary_len; i++) {
            printf("%02X ", binary_pack[i]);
        }
        printf("\n");
        printf("ASCII十六进制格式: %s\n", ascii_hex);
        
        /* 解包ASCII格式 */
        ret = ble_aoc_unpack((uint8_t*)ascii_hex, strlen(ascii_hex), &msg);
        if (ret == BLE_AOC_SUCCESS) {
            printf("解包成功!\n");
            printf("  消息ID: 0x%04X (%s)\n", msg.header.msg_id, ble_aoc_msg_name(msg.header.msg_id));
            printf("  流水号: %d\n", msg.header.seq_num);
        } else {
            printf("解包失败: %s\n", ble_aoc_strerror(ret));
        }
    }
}

/* 演示错误处理 */
static void demo_errors(void)
{
    printf("\n========================================\n");
    printf("演示: 错误处理\n");
    printf("========================================\n\n");
    
    ble_aoc_message_t msg;
    int ret;
    
    /* 测试各种错误情况 */
    printf("--- 测试各种错误情况 ---\n\n");
    
    /* 1. 空指针 */
    ret = ble_aoc_unpack(NULL, 10, &msg);
    printf("空指针测试: %s (错误码: %d)\n", ble_aoc_strerror(ret), ret);
    
    /* 2. 数据太短 */
    uint8_t short_data[] = {0x7E, 0x01, 0x02, 0x7E};
    ret = ble_aoc_unpack(short_data, sizeof(short_data), &msg);
    printf("数据太短测试: %s (错误码: %d)\n", ble_aoc_strerror(ret), ret);
    
    /* 3. 无效格式 (缺少标识位) */
    uint8_t invalid_data[] = {0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                              0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F};
    ret = ble_aoc_unpack(invalid_data, sizeof(invalid_data), &msg);
    printf("无效格式测试: %s (错误码: %d)\n", ble_aoc_strerror(ret), ret);
    
    /* 4. 校验错误 */
    uint8_t bad_checksum[] = {
        0x7E,
        0x10, 0x02, 0x00, 0x00,
        0x19, 0x01, 0x15, 0x0A, 0x1E, 0x00,
        0x00, 0x01,
        0xFF,  /* 错误的校验码 */
        0x7E
    };
    ret = ble_aoc_unpack(bad_checksum, sizeof(bad_checksum), &msg);
    printf("校验错误测试: %s (错误码: %d)\n", ble_aoc_strerror(ret), ret);
    
    printf("\n--- 打印所有错误码 ---\n\n");
    int error_codes[] = {
        BLE_AOC_SUCCESS,
        BLE_AOC_ERR_INVALID_PARAM,
        BLE_AOC_ERR_NOT_CONNECTED,
        BLE_AOC_ERR_ALREADY_CONN,
        BLE_AOC_ERR_CONNECT_FAILED,
        BLE_AOC_ERR_SEND_FAILED,
        BLE_AOC_ERR_RECV_TIMEOUT,
        BLE_AOC_ERR_RECV_FAILED,
        BLE_AOC_ERR_PACK_FAILED,
        BLE_AOC_ERR_UNPACK_FAILED,
        BLE_AOC_ERR_CHECKSUM,
        BLE_AOC_ERR_NO_DEVICE,
        BLE_AOC_ERR_DISCOVERY,
        BLE_AOC_ERR_BUFFER_FULL
    };
    
    for (int i = 0; i < (int)(sizeof(error_codes)/sizeof(error_codes[0])); i++) {
        printf("  %3d: %s\n", error_codes[i], ble_aoc_strerror(error_codes[i]));
    }
}

int main(void)
{
    printf("========================================\n");
    printf("BLE AOC 库示例 - 数据打包/解包演示\n");
    printf("========================================\n");
    
    demo_pack();
    demo_unpack();
    demo_errors();
    
    printf("\n========================================\n");
    printf("演示结束\n");
    printf("========================================\n");
    
    return 0;
}
