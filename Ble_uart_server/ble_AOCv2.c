/*
 * BLE UART透传 - 主机/从机双模式 for RK3399
 * 
 * 编译: gcc -o ble_dual_mode ble_dual_mode.c -lbluetooth -lglib-2.0 $(pkg-config --cflags glib-2.0)
 * 运行: sudo ./ble_dual_mode
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <bluetooth/bluetooth.h>
#include <bluetooth/hci.h>
#include <bluetooth/hci_lib.h>
#include <bluetooth/l2cap.h>

#include <glib.h>

#define ATT_CID 4

/* ATT协议操作码 */
#define ATT_OP_ERROR_RSP          0x01
#define ATT_OP_MTU_REQ            0x02
#define ATT_OP_MTU_RSP            0x03
#define ATT_OP_FIND_INFO_REQ      0x04
#define ATT_OP_FIND_INFO_RSP      0x05
#define ATT_OP_FIND_BY_TYPE_REQ   0x06
#define ATT_OP_FIND_BY_TYPE_RSP   0x07
#define ATT_OP_READ_BY_TYPE_REQ   0x08
#define ATT_OP_READ_BY_TYPE_RSP   0x09
#define ATT_OP_READ_REQ           0x0A
#define ATT_OP_READ_RSP           0x0B
#define ATT_OP_READ_BLOB_REQ      0x0C
#define ATT_OP_READ_BLOB_RSP      0x0D
#define ATT_OP_READ_MULTI_REQ     0x0E
#define ATT_OP_READ_MULTI_RSP     0x0F
#define ATT_OP_READ_BY_GROUP_REQ  0x10
#define ATT_OP_READ_BY_GROUP_RSP  0x11
#define ATT_OP_WRITE_REQ          0x12
#define ATT_OP_WRITE_RSP          0x13
#define ATT_OP_WRITE_CMD          0x52
#define ATT_OP_HANDLE_NOTIFY      0x1B
#define ATT_OP_HANDLE_IND         0x1D
#define ATT_OP_HANDLE_CNF         0x1E

/* ATT错误码 */
#define ATT_ERR_INVALID_HANDLE    0x01
#define ATT_ERR_READ_NOT_PERM     0x02
#define ATT_ERR_WRITE_NOT_PERM    0x03
#define ATT_ERR_INVALID_PDU       0x04
#define ATT_ERR_ATTR_NOT_FOUND    0x0A
#define ATT_ERR_UNLIKELY          0x0E

/* UUID定义 */
#define UUID_PRIMARY_SERVICE      0x2800
#define UUID_CHARACTERISTIC       0x2803
#define UUID_CCC_DESC             0x2902

/* 默认UART服务UUID */
#define UUID_UART_SERVICE_DEFAULT 0xFFE0
#define UUID_UART_CHAR_DEFAULT    0xFFE1

/* 从机模式 - 属性表句柄 */
#define HANDLE_UART_SERVICE       0x0001
#define HANDLE_UART_CHAR_DECL     0x0002
#define HANDLE_UART_CHAR_VALUE    0x0003
#define HANDLE_UART_CCC           0x0004
#define HANDLE_MAX                0x0004

#define MAX_MTU 512

/* 运行模式 */
#define MODE_SLAVE  0
#define MODE_MASTER 1

/* ======================= ACR-VFOS 协议定义 ======================= */
#define PROTOCOL_FLAG       0x7e    /* 协议标识位 */
#define PROTOCOL_ESCAPE     0x7d    /* 转义字符 */
#define PROTOCOL_ESCAPE_7E  0x02    /* 0x7e的转义后缀 */
#define PROTOCOL_ESCAPE_7D  0x01    /* 0x7d的转义后缀 */

/* ACR-VFOS 消息ID定义 */
#define MSG_ID_LOGIN        0x1002  /* 机器人登录 */
#define MSG_ID_REALTIME     0x1003  /* 实时信息上报 */
#define MSG_ID_CTRL_ACK     0x1001  /* 控制器通用应答 */
#define MSG_ID_COMMAND      0x1103  /* 后台下发命令 */
#define MSG_ID_PLATFORM_ACK 0x1101  /* 后台通用应答 */

/* 协议缓冲区大小 */
#define PROTOCOL_BUF_SIZE   512

/* 全局变量 */
static int run_mode = MODE_SLAVE;           /* 运行模式 */
static int server_fd = -1;
static int client_fd = -1;
static GMainLoop *main_loop = NULL;
static GIOChannel *client_channel = NULL;
static uint16_t mtu = 23;
static uint16_t ccc_value = 0;
static uint8_t uart_value[MAX_MTU];
static int uart_value_len = 0;
static const char *device_name = "RK3399-UART";

/* 主机模式专用变量 */
static char target_mac[18] = {0};           /* 目标设备MAC地址 */
static uint16_t target_service_uuid = UUID_UART_SERVICE_DEFAULT;   /* 目标服务UUID */
static uint16_t target_char_uuid = UUID_UART_CHAR_DEFAULT;         /* 目标特征值UUID */
static uint16_t discovered_char_handle = 0;  /* 发现的特征值handle */
static uint16_t discovered_ccc_handle = 0;   /* 发现的CCC handle */
static uint16_t discovered_service_start = 0; /* 发现的服务起始handle */
static uint16_t discovered_service_end = 0;   /* 发现的服务结束handle */
static uint16_t last_service_end = 0;         /* 上一个服务的结束handle，用于继续发现 */
static int discovery_state = 0;              /* 服务发现状态 */

/* ======================= ACR-VFOS 协议解析函数 ======================= */

/**
 * 检查数据是否为ACR-VFOS协议格式
 * @param data 数据指针
 * @param len 数据长度
 * @return 1-是协议数据, 0-不是
 */
static int is_acr_vfos_protocol(const uint8_t *data, int len)
{
    /* 最小长度检查: 标识位(1) + 消息头(12) + 校验码(1) + 标识位(1) = 15 */
    if (len < 15) {
        return 0;
    }
    
    /* 检查首尾标识位 */
    if (data[0] == PROTOCOL_FLAG && data[len - 1] == PROTOCOL_FLAG) {
        return 1;
    }
    
    return 0;
}
/* ======================= ASCII十六进制转换函数 ======================= */

/**
 * 检查字符是否为十六进制字符
 */
static int is_hex_char(char c)
{
    return (c >= '0' && c <= '9') ||
        (c >= 'A' && c <= 'F') ||
        (c >= 'a' && c <= 'f');
}

/**
 * 将单个十六进制字符转换为数值
 */
static uint8_t hex_char_to_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return 0;
}

/**
 * 检查是否为ASCII十六进制协议格式（无空格）
 * 例如: "7E100300031A..."
 */
static int is_ascii_hex_protocol(const uint8_t* data, int len)
{
    /* 最小长度: "7E" + 内容 + "7E"，协议最小15字节 = 30个ASCII字符 */
    if (len < 30) return 0;

    /* 长度必须为偶数 */
    if (len % 2 != 0) return 0;

    /* 检查是否以 "7E" 或 "7e" 开头 */
    if (!(data[0] == '7' && (data[1] == 'E' || data[1] == 'e'))) {
        return 0;
    }

    /* 检查是否以 "7E" 或 "7e" 结尾 */
    if (!(data[len - 2] == '7' && (data[len - 1] == 'E' || data[len - 1] == 'e'))) {
        return 0;
    }

    /* 检查所有字符是否都是十六进制字符 */
    for (int i = 0; i < len; i++) {
        if (!is_hex_char(data[i])) {
            return 0;
        }
    }

    return 1;
}

/**
 * 将ASCII十六进制字符串转换为二进制数据（无空格格式）
 * 例如: "7E100300" -> {0x7E, 0x10, 0x03, 0x00}
 * @return 转换后的字节数，-1表示失败
 */
static int ascii_hex_to_binary(const uint8_t* input, int input_len, uint8_t* output, int output_max)
{
    /* 长度必须为偶数 */
    if (input_len % 2 != 0) {
        return -1;
    }

    int out_len = input_len / 2;
    if (out_len > output_max) {
        return -1;
    }

    for (int i = 0; i < out_len; i++) {
        char hi = input[i * 2];
        char lo = input[i * 2 + 1];

        if (!is_hex_char(hi) || !is_hex_char(lo)) {
            return -1;
        }

        output[i] = (hex_char_to_val(hi) << 4) | hex_char_to_val(lo);
    }

    return out_len;
}
/**
 * 转义还原处理
 * @param input 输入数据（不含首尾标识位）
 * @param input_len 输入数据长度
 * @param output 输出缓冲区
 * @param output_max 输出缓冲区最大长度
 * @return 还原后的数据长度，-1表示错误
 */
static int protocol_unescape(const uint8_t *input, int input_len, uint8_t *output, int output_max)
{
    int out_pos = 0;
    int i = 0;
    
    while (i < input_len && out_pos < output_max) {
        if (input[i] == PROTOCOL_ESCAPE) {
            /* 转义字符，查看下一个字节 */
            if (i + 1 >= input_len) {
                printf("[协议错误] 转义字符后无数据\n");
                return -1;
            }
            
            if (input[i + 1] == PROTOCOL_ESCAPE_7E) {
                /* 0x7d 0x02 -> 0x7e */
                output[out_pos++] = PROTOCOL_FLAG;
                i += 2;
            } else if (input[i + 1] == PROTOCOL_ESCAPE_7D) {
                /* 0x7d 0x01 -> 0x7d */
                output[out_pos++] = PROTOCOL_ESCAPE;
                i += 2;
            } else {
                printf("[协议错误] 无效的转义序列: 0x7d 0x%02X\n", input[i + 1]);
                return -1;
            }
        } else {
            output[out_pos++] = input[i++];
        }
    }
    
    return out_pos;
}

/**
 * 计算XOR校验码
 * @param data 数据指针（从消息头开始，到消息体结束）
 * @param len 数据长度
 * @return 校验码
 */
static uint8_t calculate_checksum(const uint8_t *data, int len)
{
    uint8_t checksum = 0;
    for (int i = 0; i < len; i++) {
        checksum ^= data[i];
    }
    return checksum;
}

/**
 * 获取消息ID名称
 */
static const char* get_msg_id_name(uint16_t msg_id)
{
    switch (msg_id) {
        case MSG_ID_LOGIN:        return "机器人登录";
        case MSG_ID_REALTIME:     return "实时信息上报";
        case MSG_ID_CTRL_ACK:     return "控制器通用应答";
        case MSG_ID_COMMAND:      return "后台下发命令";
        case MSG_ID_PLATFORM_ACK: return "后台通用应答";
        default:                  return "未知消息";
    }
}

/**
 * 打印十六进制数据
 */
static void print_hex_data(const char *prefix, const uint8_t *data, int len)
{
    printf("%s", prefix);
    for (int i = 0; i < len; i++) {
        printf("%02X ", data[i]);
    }
    printf("\n");
}

/**
 * 解析ACR-VFOS协议消息头
 */
static void parse_protocol_header(const uint8_t *data, int len)
{
    if (len < 12) {
        printf("[协议] 消息头长度不足\n");
        return;
    }
    
    /* 解析消息头 */
    uint16_t msg_id = (data[0] << 8) | data[1];
    uint16_t body_len = (data[2] << 8) | data[3];
    
    /* 解析时间戳 */
    int year = 2000 + data[4];
    int month = data[5];
    int day = data[6];
    int hour = data[7];
    int minute = data[8];
    int second = data[9];
    
    uint16_t seq_num = (data[10] << 8) | data[11];
    
    printf("[协议] ┌─────────────────────────────────────\n");
    printf("[协议] │ 消息ID: 0x%04X (%s)\n", msg_id, get_msg_id_name(msg_id));
    printf("[协议] │ 消息体长度: %d 字节\n", body_len);
    printf("[协议] │ 时间戳: %04d-%02d-%02d %02d:%02d:%02d\n", 
           year, month, day, hour, minute, second);
    printf("[协议] │ 流水号: %d (0x%04X)\n", seq_num, seq_num);
    printf("[协议] └─────────────────────────────────────\n");
    
    /* 如果有消息体，打印消息体 */
    if (len > 12 && body_len > 0) {
        int actual_body_len = len - 12;
        printf("[协议] 消息体 (%d 字节): ", actual_body_len);
        for (int i = 12; i < len && i < 12 + body_len; i++) {
            printf("%02X ", data[i]);
        }
        printf("\n");
    }
}

/**
 * 处理ACR-VFOS协议数据
 * @param data 原始接收数据（含首尾标识位）
 * @param len 数据长度
 * @return 1-处理成功, 0-处理失败
 */
static int process_acr_vfos_protocol(const uint8_t *data, int len)
{
    uint8_t unescaped[PROTOCOL_BUF_SIZE];
    int unescaped_len;
    
    printf("\n[协议] ========== ACR-VFOS 协议数据 ==========\n");
    
    /* 打印原始接收数据 */
    print_hex_data("[协议] 原始数据: ", data, len);
    
    /* 去掉首尾标识位 */
    const uint8_t *inner_data = data + 1;
    int inner_len = len - 2;
    
    /* 转义还原 */
    unescaped_len = protocol_unescape(inner_data, inner_len, unescaped, sizeof(unescaped));
    if (unescaped_len < 0) {
        printf("[协议] 转义还原失败!\n");
        return 0;
    }
    
    /* 打印还原后的数据 */
    print_hex_data("[协议] 还原数据: ", unescaped, unescaped_len);
    
    /* 校验码验证 */
    if (unescaped_len < 2) {
        printf("[协议] 数据长度不足，无法校验\n");
        return 0;
    }
    
    /* 校验码是最后一个字节 */
    uint8_t received_checksum = unescaped[unescaped_len - 1];
    /* 计算校验码（从消息头到消息体，不含校验码本身） */
    uint8_t calculated_checksum = calculate_checksum(unescaped, unescaped_len - 1);
    
    printf("[协议] 校验码: 接收=0x%02X, 计算=0x%02X ", received_checksum, calculated_checksum);
    
    if (received_checksum == calculated_checksum) {
        printf("✓ 校验通过\n");
    } else {
        printf("✗ 校验失败!\n");
        printf("[协议] ==========================================\n\n");
        return 0;
    }
    
    /* 解析消息头（不含校验码） */
    parse_protocol_header(unescaped, unescaped_len - 1);
    
    printf("[协议] ==========================================\n\n");
    
    return 1;
}

/* ======================= 公共函数 ======================= */

/* 发送ATT响应/请求 */
static int send_att_response(int fd, uint8_t *data, int len)
{
    return write(fd, data, len);
}

/* 发送ATT错误响应 */
static void send_error_response(int fd, uint8_t opcode, uint16_t handle, uint8_t error)
{
    uint8_t buf[5];
    buf[0] = ATT_OP_ERROR_RSP;
    buf[1] = opcode;
    buf[2] = handle & 0xFF;
    buf[3] = (handle >> 8) & 0xFF;
    buf[4] = error;
    send_att_response(fd, buf, 5);
    printf("[DEBUG] 发送错误响应: opcode=0x%02X, handle=0x%04X, error=0x%02X\n", opcode, handle, error);
}

/* ======================= 从机模式函数 ======================= */

/* 处理MTU交换请求 */
static void handle_mtu_request(int fd, uint8_t *data, int len)
{
    if (len < 3) {
        send_error_response(fd, ATT_OP_MTU_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }
    
    uint16_t client_mtu = data[1] | (data[2] << 8);
    mtu = (client_mtu < MAX_MTU) ? client_mtu : MAX_MTU;
    
    uint8_t rsp[3];
    rsp[0] = ATT_OP_MTU_RSP;
    rsp[1] = mtu & 0xFF;
    rsp[2] = (mtu >> 8) & 0xFF;
    send_att_response(fd, rsp, 3);
    
    printf("[MTU] 协商MTU: %d\n", mtu);
}

/* 处理Read By Group Type请求 (发现服务) */
static void handle_read_by_group_type(int fd, uint8_t *data, int len)
{
    if (len < 7) {
        send_error_response(fd, ATT_OP_READ_BY_GROUP_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }
    
    uint16_t start_handle = data[1] | (data[2] << 8);
    uint16_t end_handle = data[3] | (data[4] << 8);
    uint16_t uuid = data[5] | (data[6] << 8);
    
    printf("[DEBUG] Read By Group Type: start=0x%04X, end=0x%04X, uuid=0x%04X\n", 
           start_handle, end_handle, uuid);
    
    if (uuid != UUID_PRIMARY_SERVICE) {
        send_error_response(fd, ATT_OP_READ_BY_GROUP_REQ, start_handle, ATT_ERR_ATTR_NOT_FOUND);
        return;
    }
    
    if (start_handle <= HANDLE_UART_SERVICE && end_handle >= HANDLE_UART_SERVICE) {
        uint8_t rsp[8];
        rsp[0] = ATT_OP_READ_BY_GROUP_RSP;
        rsp[1] = 6;
        rsp[2] = HANDLE_UART_SERVICE & 0xFF;
        rsp[3] = (HANDLE_UART_SERVICE >> 8) & 0xFF;
        rsp[4] = HANDLE_UART_CCC & 0xFF;
        rsp[5] = (HANDLE_UART_CCC >> 8) & 0xFF;
        rsp[6] = UUID_UART_SERVICE_DEFAULT & 0xFF;
        rsp[7] = (UUID_UART_SERVICE_DEFAULT >> 8) & 0xFF;
        
        printf("[DEBUG] 返回服务: UUID=0x%04X, handles=0x%04X-0x%04X\n",
               UUID_UART_SERVICE_DEFAULT, HANDLE_UART_SERVICE, HANDLE_UART_CCC);
        send_att_response(fd, rsp, 8);
    } else {
        send_error_response(fd, ATT_OP_READ_BY_GROUP_REQ, start_handle, ATT_ERR_ATTR_NOT_FOUND);
    }
}

/* 处理Read By Type请求 (发现特征值) */
static void handle_read_by_type(int fd, uint8_t *data, int len)
{
    if (len < 7) {
        send_error_response(fd, ATT_OP_READ_BY_TYPE_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }
    
    uint16_t start_handle = data[1] | (data[2] << 8);
    uint16_t end_handle = data[3] | (data[4] << 8);
    uint16_t uuid = data[5] | (data[6] << 8);
    
    printf("[DEBUG] Read By Type: start=0x%04X, end=0x%04X, uuid=0x%04X\n",
           start_handle, end_handle, uuid);
    
    if (uuid == UUID_CHARACTERISTIC) {
        if (start_handle <= HANDLE_UART_CHAR_DECL && end_handle >= HANDLE_UART_CHAR_DECL) {
            uint8_t rsp[9];
            rsp[0] = ATT_OP_READ_BY_TYPE_RSP;
            rsp[1] = 7;
            rsp[2] = HANDLE_UART_CHAR_DECL & 0xFF;
            rsp[3] = (HANDLE_UART_CHAR_DECL >> 8) & 0xFF;
            rsp[4] = 0x1E;
            rsp[5] = HANDLE_UART_CHAR_VALUE & 0xFF;
            rsp[6] = (HANDLE_UART_CHAR_VALUE >> 8) & 0xFF;
            rsp[7] = UUID_UART_CHAR_DEFAULT & 0xFF;
            rsp[8] = (UUID_UART_CHAR_DEFAULT >> 8) & 0xFF;
            
            printf("[DEBUG] 返回特征值: UUID=0x%04X, value_handle=0x%04X\n",
                   UUID_UART_CHAR_DEFAULT, HANDLE_UART_CHAR_VALUE);
            send_att_response(fd, rsp, 9);
            return;
        }
    }
    
    send_error_response(fd, ATT_OP_READ_BY_TYPE_REQ, start_handle, ATT_ERR_ATTR_NOT_FOUND);
}

/* 处理Find Information请求 */
static void handle_find_info(int fd, uint8_t *data, int len)
{
    if (len < 5) {
        send_error_response(fd, ATT_OP_FIND_INFO_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }
    
    uint16_t start_handle = data[1] | (data[2] << 8);
    uint16_t end_handle = data[3] | (data[4] << 8);
    
    printf("[DEBUG] Find Info: start=0x%04X, end=0x%04X\n", start_handle, end_handle);
    
    uint8_t rsp[64];
    int pos = 0;
    rsp[pos++] = ATT_OP_FIND_INFO_RSP;
    rsp[pos++] = 0x01;
    
    int found = 0;
    
    for (uint16_t h = start_handle; h <= end_handle && h <= HANDLE_MAX; h++) {
        uint16_t uuid = 0;
        
        switch (h) {
            case HANDLE_UART_SERVICE:
                uuid = UUID_PRIMARY_SERVICE;
                break;
            case HANDLE_UART_CHAR_DECL:
                uuid = UUID_CHARACTERISTIC;
                break;
            case HANDLE_UART_CHAR_VALUE:
                uuid = UUID_UART_CHAR_DEFAULT;
                break;
            case HANDLE_UART_CCC:
                uuid = UUID_CCC_DESC;
                break;
        }
        
        if (uuid != 0) {
            rsp[pos++] = h & 0xFF;
            rsp[pos++] = (h >> 8) & 0xFF;
            rsp[pos++] = uuid & 0xFF;
            rsp[pos++] = (uuid >> 8) & 0xFF;
            found = 1;
            printf("[DEBUG] Find Info返回: handle=0x%04X, uuid=0x%04X\n", h, uuid);
            break;
        }
    }
    
    if (!found) {
        send_error_response(fd, ATT_OP_FIND_INFO_REQ, start_handle, ATT_ERR_ATTR_NOT_FOUND);
        return;
    }
    
    send_att_response(fd, rsp, pos);
}

/* 处理Read请求 */
static void handle_read(int fd, uint8_t *data, int len)
{
    if (len < 3) {
        send_error_response(fd, ATT_OP_READ_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }
    
    uint16_t handle = data[1] | (data[2] << 8);
    
    printf("[DEBUG] Read请求: handle=0x%04X\n", handle);
    
    uint8_t rsp[256];
    int pos = 0;
    rsp[pos++] = ATT_OP_READ_RSP;
    
    switch (handle) {
        case HANDLE_UART_SERVICE:
            rsp[pos++] = UUID_UART_SERVICE_DEFAULT & 0xFF;
            rsp[pos++] = (UUID_UART_SERVICE_DEFAULT >> 8) & 0xFF;
            break;
            
        case HANDLE_UART_CHAR_DECL:
            rsp[pos++] = 0x1E;
            rsp[pos++] = HANDLE_UART_CHAR_VALUE & 0xFF;
            rsp[pos++] = (HANDLE_UART_CHAR_VALUE >> 8) & 0xFF;
            rsp[pos++] = UUID_UART_CHAR_DEFAULT & 0xFF;
            rsp[pos++] = (UUID_UART_CHAR_DEFAULT >> 8) & 0xFF;
            break;
            
        case HANDLE_UART_CHAR_VALUE:
            if (uart_value_len > 0) {
                memcpy(&rsp[pos], uart_value, uart_value_len);
                pos += uart_value_len;
            }
            break;
            
        case HANDLE_UART_CCC:
            rsp[pos++] = ccc_value & 0xFF;
            rsp[pos++] = (ccc_value >> 8) & 0xFF;
            break;
            
        default:
            send_error_response(fd, ATT_OP_READ_REQ, handle, ATT_ERR_INVALID_HANDLE);
            return;
    }
    
    send_att_response(fd, rsp, pos);
}

/* 处理Write请求（从机模式） */
/* 处理Write请求（从机模式） */
static void handle_write_slave(int fd, uint8_t* data, int len, int need_response)
{
    if (len < 3) {
        if (need_response)
            send_error_response(fd, ATT_OP_WRITE_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }

    uint16_t handle = data[1] | (data[2] << 8);
    uint8_t* value = &data[3];
    int value_len = len - 3;

    printf("[DEBUG] Write请求: handle=0x%04X, len=%d, need_rsp=%d\n", handle, value_len, need_response);

    switch (handle) {
    case HANDLE_UART_CHAR_VALUE:
    {
        memcpy(uart_value, value, value_len);
        uart_value_len = value_len;

        /* 用于存储转换后的二进制数据 */
        uint8_t binary_data[PROTOCOL_BUF_SIZE];
        int binary_len = 0;
        const uint8_t* data_to_parse = value;
        int parse_len = value_len;

        /* 优先级1: 检查是否为真正的二进制协议数据 */
        if (is_acr_vfos_protocol(value, value_len)) {
            printf("[DEBUG] 检测到: 二进制协议格式\n");
            process_acr_vfos_protocol(value, value_len);
        }
        /* 优先级2: 检查是否为ASCII十六进制格式（无空格） */
        else if (is_ascii_hex_protocol(value, value_len)) {
            printf("[DEBUG] 检测到: ASCII十六进制格式（无空格）\n");

            /* 转换为二进制 */
            binary_len = ascii_hex_to_binary(value, value_len, binary_data, sizeof(binary_data));

            if (binary_len > 0) {
                printf("[DEBUG] 转换结果 (%d字节): ", binary_len);
                for (int i = 0; i < binary_len; i++) {
                    printf("%02X ", binary_data[i]);
                }
                printf("\n");

                /* 验证转换后的数据是否为协议格式 */
                if (is_acr_vfos_protocol(binary_data, binary_len)) {
                    process_acr_vfos_protocol(binary_data, binary_len);
                }
                else {
                    printf("[警告] 转换后的数据不符合协议格式\n");
                }
            }
            else {
                printf("[错误] ASCII十六进制转换失败\n");
            }
        }
        /* 其他: 普通数据 */
        else {
            printf("[DEBUG] 检测到: 普通数据\n");
            /* 尝试作为字符串打印（如果是可打印字符） */
            int printable = 1;
            for (int i = 0; i < value_len; i++) {
                if (value[i] < 32 || value[i] > 126) {
                    if (value[i] != '\r' && value[i] != '\n' && value[i] != '\t') {
                        printable = 0;
                        break;
                    }
                }
            }

            if (printable) {
                uart_value[value_len] = '\0';
                printf("[接收] 主机发来(文本): %s\n", uart_value);
            }
            else {
                printf("[接收] 主机发来(HEX): ");
                for (int i = 0; i < value_len; i++) {
                    printf("%02X ", value[i]);
                }
                printf("\n");
            }
        }
        break;
    }

    case HANDLE_UART_CCC:
        if (value_len >= 2) {
            ccc_value = value[0] | (value[1] << 8);
            if (ccc_value & 0x01) {
                printf("[通知] 主机已订阅通知\n");
            }
            else {
                printf("[通知] 主机已取消订阅\n");
            }
        }
        break;

    default:
        if (need_response)
            send_error_response(fd, ATT_OP_WRITE_REQ, handle, ATT_ERR_INVALID_HANDLE);
        return;
    }

    if (need_response) {
        uint8_t rsp[1] = { ATT_OP_WRITE_RSP };
        send_att_response(fd, rsp, 1);
    }
}

/* 发送通知给主机（从机模式） */
static void send_notification_slave(const uint8_t *data, int len)
{
    if (client_fd < 0) {
        printf("[错误] 未连接\n");
        return;
    }
    
    if (!(ccc_value & 0x01)) {
        printf("[错误] 主机未订阅通知\n");
        return;
    }
    
    uint8_t buf[MAX_MTU];
    buf[0] = ATT_OP_HANDLE_NOTIFY;
    buf[1] = HANDLE_UART_CHAR_VALUE & 0xFF;
    buf[2] = (HANDLE_UART_CHAR_VALUE >> 8) & 0xFF;
    
    int copy_len = (len < mtu - 3) ? len : mtu - 3;
    memcpy(&buf[3], data, copy_len);
    
    if (write(client_fd, buf, 3 + copy_len) > 0) {
        printf("[发送] 发送给主机: %.*s\n", copy_len, data);
    }
}

/* 处理ATT数据包（从机模式） */
static void handle_att_pdu_slave(int fd, uint8_t *data, int len)
{
    if (len < 1) return;
    
    uint8_t opcode = data[0];
    
    printf("[DEBUG] 收到ATT包: opcode=0x%02X, len=%d\n", opcode, len);
    
    switch (opcode) {
        case ATT_OP_MTU_REQ:
            handle_mtu_request(fd, data, len);
            break;
            
        case ATT_OP_READ_BY_GROUP_REQ:
            handle_read_by_group_type(fd, data, len);
            break;
            
        case ATT_OP_READ_BY_TYPE_REQ:
            handle_read_by_type(fd, data, len);
            break;
            
        case ATT_OP_FIND_INFO_REQ:
            handle_find_info(fd, data, len);
            break;
            
        case ATT_OP_READ_REQ:
            handle_read(fd, data, len);
            break;
            
        case ATT_OP_WRITE_REQ:
            handle_write_slave(fd, data, len, 1);
            break;
            
        case ATT_OP_WRITE_CMD:
            handle_write_slave(fd, data, len, 0);
            break;
            
        default:
            printf("[警告] 未知ATT操作码: 0x%02X\n", opcode);
            send_error_response(fd, opcode, 0, ATT_ERR_UNLIKELY);
            break;
    }
}

/* ======================= 主机模式函数 ======================= */

/* 主机模式：发送MTU请求 */
static void master_send_mtu_request(void)
{
    uint8_t buf[3];
    buf[0] = ATT_OP_MTU_REQ;
    buf[1] = MAX_MTU & 0xFF;
    buf[2] = (MAX_MTU >> 8) & 0xFF;
    
    write(client_fd, buf, 3);
    printf("[主机] 发送MTU请求: %d\n", MAX_MTU);
}

/* 主机模式：发送服务发现请求 */
static void master_discover_services(uint16_t start_handle)
{
    uint8_t buf[7];
    buf[0] = ATT_OP_READ_BY_GROUP_REQ;
    buf[1] = start_handle & 0xFF;
    buf[2] = (start_handle >> 8) & 0xFF;
    buf[3] = 0xFF;  /* end handle low */
    buf[4] = 0xFF;  /* end handle high */
    buf[5] = UUID_PRIMARY_SERVICE & 0xFF;
    buf[6] = (UUID_PRIMARY_SERVICE >> 8) & 0xFF;
    
    write(client_fd, buf, 7);
    printf("[主机] 发送服务发现请求 (从0x%04X开始)...\n", start_handle);
}

/* 主机模式：发送特征值发现请求 */
static void master_discover_characteristics(uint16_t start, uint16_t end)
{
    uint8_t buf[7];
    buf[0] = ATT_OP_READ_BY_TYPE_REQ;
    buf[1] = start & 0xFF;
    buf[2] = (start >> 8) & 0xFF;
    buf[3] = end & 0xFF;
    buf[4] = (end >> 8) & 0xFF;
    buf[5] = UUID_CHARACTERISTIC & 0xFF;
    buf[6] = (UUID_CHARACTERISTIC >> 8) & 0xFF;
    
    write(client_fd, buf, 7);
    printf("[主机] 发送特征值发现请求: 0x%04X-0x%04X\n", start, end);
}

/* 主机模式：发送Find Info请求（查找CCC） */
static void master_find_info(uint16_t start, uint16_t end)
{
    uint8_t buf[5];
    buf[0] = ATT_OP_FIND_INFO_REQ;
    buf[1] = start & 0xFF;
    buf[2] = (start >> 8) & 0xFF;
    buf[3] = end & 0xFF;
    buf[4] = (end >> 8) & 0xFF;
    
    write(client_fd, buf, 5);
    printf("[主机] 发送Find Info请求: 0x%04X-0x%04X\n", start, end);
}

/* 主机模式：订阅通知 */
static void master_subscribe_notifications(void)
{
    if (discovered_ccc_handle == 0) {
        printf("[主机] 未找到CCC handle\n");
        return;
    }
    
    uint8_t buf[5];
    buf[0] = ATT_OP_WRITE_REQ;
    buf[1] = discovered_ccc_handle & 0xFF;
    buf[2] = (discovered_ccc_handle >> 8) & 0xFF;
    buf[3] = 0x01;  /* 开启通知 */
    buf[4] = 0x00;
    
    write(client_fd, buf, 5);
    printf("[主机] 订阅通知: CCC handle=0x%04X\n", discovered_ccc_handle);
}

/* 主机模式：发送数据给从机 */
static void master_send_data(const uint8_t *data, int len)
{
    if (client_fd < 0) {
        printf("[错误] 未连接\n");
        return;
    }
    
    if (discovered_char_handle == 0) {
        printf("[错误] 未发现特征值handle\n");
        return;
    }
    
    uint8_t buf[MAX_MTU];
    buf[0] = ATT_OP_WRITE_CMD;  /* 0x52 写入命令，不需要响应 */
    buf[1] = discovered_char_handle & 0xFF;
    buf[2] = (discovered_char_handle >> 8) & 0xFF;
    
    int copy_len = (len < mtu - 3) ? len : mtu - 3;
    memcpy(&buf[3], data, copy_len);
    
    if (write(client_fd, buf, 3 + copy_len) > 0) {
        printf("[发送] 发送给从机: %.*s\n", copy_len, data);
    }
}

/* 主机模式：处理ATT响应 */
static void handle_att_pdu_master(int fd, uint8_t *data, int len)
{
    if (len < 1) return;
    
    uint8_t opcode = data[0];
    
    printf("[DEBUG] 收到ATT响应: opcode=0x%02X, len=%d\n", opcode, len);
    
    switch (opcode) {
        case ATT_OP_MTU_RSP:
            if (len >= 3) {
                mtu = data[1] | (data[2] << 8);
                printf("[主机] MTU协商完成: %d\n", mtu);
                /* 开始服务发现，从0x0001开始 */
                discovery_state = 1;
                last_service_end = 0;
                master_discover_services(0x0001);
            }
            break;
            
        case ATT_OP_MTU_REQ:
            /* 从机也发送了MTU请求，回复它 */
            if (len >= 3) {
                uint16_t slave_mtu = data[1] | (data[2] << 8);
                mtu = (slave_mtu < MAX_MTU) ? slave_mtu : MAX_MTU;
                
                uint8_t rsp[3];
                rsp[0] = ATT_OP_MTU_RSP;
                rsp[1] = mtu & 0xFF;
                rsp[2] = (mtu >> 8) & 0xFF;
                write(client_fd, rsp, 3);
                printf("[主机] 回复从机MTU请求: %d\n", mtu);
            }
            break;
            
        case ATT_OP_READ_BY_GROUP_RSP:
            /* 服务发现响应 */
            if (len >= 4) {
                uint8_t record_len = data[1];
                int num_records = (len - 2) / record_len;
                int found_target = 0;
                
                printf("[主机] 服务发现响应: %d 个服务\n", num_records);
                
                /* 遍历所有返回的服务 */
                for (int i = 0; i < num_records; i++) {
                    int offset = 2 + i * record_len;
                    uint16_t start = data[offset] | (data[offset + 1] << 8);
                    uint16_t end = data[offset + 2] | (data[offset + 3] << 8);
                    uint16_t uuid = data[offset + 4] | (data[offset + 5] << 8);
                    
                    printf("[主机]   服务 %d: UUID=0x%04X, handles=0x%04X-0x%04X\n", 
                           i + 1, uuid, start, end);
                    
                    /* 记录最后一个服务的结束handle */
                    last_service_end = end;
                    
                    /* 检查是否是目标服务 */
                    if (uuid == target_service_uuid) {
                        printf("[主机] ★ 找到目标服务 0x%04X!\n", target_service_uuid);
                        discovered_service_start = start;
                        discovered_service_end = end;
                        found_target = 1;
                    }
                }
                
                if (found_target) {
                    /* 找到目标服务，开始发现特征值 */
                    discovery_state = 2;
                    master_discover_characteristics(discovered_service_start, discovered_service_end);
                } else if (last_service_end < 0xFFFF) {
                    /* 没找到，继续发现更多服务 */
                    printf("[主机] 继续发现更多服务...\n");
                    master_discover_services(last_service_end + 1);
                } else {
                    printf("[主机] 服务发现完成，未找到目标服务 0x%04X\n", target_service_uuid);
                }
            }
            break;
            
        case ATT_OP_READ_BY_TYPE_RSP:
            /* 特征值发现响应 */
            if (len >= 9 && data[1] == 7) {
                uint16_t char_handle = data[2] | (data[3] << 8);
                uint8_t properties = data[4];
                uint16_t value_handle = data[5] | (data[6] << 8);
                uint16_t uuid = data[7] | (data[8] << 8);
                
                printf("[主机] 发现特征值: UUID=0x%04X, value_handle=0x%04X, props=0x%02X\n", 
                       uuid, value_handle, properties);
                
                if (uuid == target_char_uuid) {
                    printf("[主机] 找到目标特征值 0x%04X!\n", target_char_uuid);
                    discovered_char_handle = value_handle;
                    discovery_state = 3;
                    /* 查找CCC描述符 */
                    master_find_info(value_handle + 1, value_handle + 1);
                }
            }
            break;
            
        case ATT_OP_FIND_INFO_RSP:
            /* Find Info响应 */
            if (len >= 6 && data[1] == 0x01) {
                uint16_t handle = data[2] | (data[3] << 8);
                uint16_t uuid = data[4] | (data[5] << 8);
                
                printf("[主机] Find Info: handle=0x%04X, uuid=0x%04X\n", handle, uuid);
                
                if (uuid == UUID_CCC_DESC) {
                    discovered_ccc_handle = handle;
                    printf("[主机] 找到CCC描述符: handle=0x%04X\n", handle);
                    discovery_state = 4;
                    master_subscribe_notifications();
                }
            }
            break;
            
        case ATT_OP_WRITE_RSP:
            printf("[主机] 写入成功\n");
            if (discovery_state == 4) {
                discovery_state = 5;
                printf("========================================\n");
                printf("[主机] 连接就绪! 可以开始收发数据\n");
                printf("输入文字并回车发送数据给从机\n");
                printf("========================================\n");
            }
            break;
            
        case ATT_OP_HANDLE_NOTIFY:
            /* 收到从机的通知 */
            if (len >= 3) {
                uint16_t handle = data[1] | (data[2] << 8);
                int data_len = len - 3;
                
                printf("[接收] 从机发来 (handle=0x%04X): ", handle);
                /* 打印数据 */
                for (int i = 0; i < data_len; i++) {
                    printf("%c", data[3 + i]);
                }
                printf("\n");
            }
            break;
            
        case ATT_OP_ERROR_RSP:
            if (len >= 5) {
                uint8_t req_opcode = data[1];
                uint16_t handle = data[2] | (data[3] << 8);
                uint8_t error = data[4];
                printf("[主机] 错误响应: req=0x%02X, handle=0x%04X, error=0x%02X\n", 
                       req_opcode, handle, error);
                
                /* 服务发现完成（没有更多服务） */
                if (error == ATT_ERR_ATTR_NOT_FOUND) {
                    if (req_opcode == ATT_OP_READ_BY_GROUP_REQ && discovery_state == 1) {
                        printf("[主机] 服务发现完成，未找到目标服务 0x%04X\n", target_service_uuid);
                    } else if (req_opcode == ATT_OP_FIND_INFO_REQ && discovery_state == 3) {
                        /* 没找到CCC，但仍然可以发送数据 */
                        printf("[主机] 未找到CCC描述符，但可以尝试发送数据\n");
                        discovery_state = 5;
                        printf("========================================\n");
                        printf("[主机] 连接就绪! 可以开始发送数据 (无通知功能)\n");
                        printf("输入文字并回车发送数据给从机\n");
                        printf("========================================\n");
                    }
                }
            }
            break;
            
        default:
            printf("[主机] 未处理的响应: 0x%02X\n", opcode);
            break;
    }
}

/* ======================= 回调函数 ======================= */

/* 客户端/连接数据回调 */
static gboolean client_data_callback(GIOChannel *channel, GIOCondition condition, gpointer user_data)
{
    if (condition & (G_IO_HUP | G_IO_ERR | G_IO_NVAL)) {
        printf("[断开] 连接已断开\n");
        client_fd = -1;
        ccc_value = 0;
        discovery_state = 0;
        discovered_char_handle = 0;
        discovered_ccc_handle = 0;
        discovered_service_start = 0;
        discovered_service_end = 0;
        last_service_end = 0;
        return FALSE;
    }
    
    uint8_t buf[MAX_MTU];
    int len = read(client_fd, buf, sizeof(buf));
    
    if (len <= 0) {
        printf("[断开] 连接已断开\n");
        client_fd = -1;
        ccc_value = 0;
        return FALSE;
    }
    
    if (run_mode == MODE_SLAVE) {
        handle_att_pdu_slave(client_fd, buf, len);
    } else {
        handle_att_pdu_master(client_fd, buf, len);
    }
    
    return TRUE;
}

/* 服务器连接回调（从机模式） */
static gboolean server_accept_callback(GIOChannel *channel, GIOCondition condition, gpointer user_data)
{
    struct sockaddr_l2 addr;
    socklen_t addrlen = sizeof(addr);
    
    client_fd = accept(server_fd, (struct sockaddr *)&addr, &addrlen);
    if (client_fd < 0) {
        perror("accept");
        return TRUE;
    }
    
    char addr_str[18];
    ba2str(&addr.l2_bdaddr, addr_str);
    printf("[连接] 主机已连接: %s\n", addr_str);
    
    mtu = 23;
    ccc_value = 0;
    
    client_channel = g_io_channel_unix_new(client_fd);
    g_io_add_watch(client_channel, G_IO_IN | G_IO_HUP | G_IO_ERR | G_IO_NVAL,
                   client_data_callback, NULL);
    
    return TRUE;
}

/* 标准输入回调 */
static gboolean stdin_callback(GIOChannel *channel, GIOCondition condition, gpointer user_data)
{
    char buf[256];
    
    if (fgets(buf, sizeof(buf), stdin) == NULL) {
        return TRUE;
    }
    
    int len = strlen(buf);
    if (len > 0 && buf[len-1] == '\n') {
        buf[len-1] = '\0';
        len--;
    }
    
    if (len > 0) {
        if (run_mode == MODE_SLAVE) {
            send_notification_slave((uint8_t *)buf, len);
        } else {
            master_send_data((uint8_t *)buf, len);
        }
    }
    
    return TRUE;
}

/* ======================= 初始化函数 ======================= */

/* 设置广播参数（从机模式） */
static int setup_advertising(int dev_id)
{
    int dd = hci_open_dev(dev_id);
    if (dd < 0) {
        perror("hci_open_dev");
        return -1;
    }
    
    hci_le_set_advertise_enable(dd, 0, 1000);
    
    struct hci_request rq;
    le_set_advertising_parameters_cp adv_params;
    uint8_t status;
    
    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.min_interval = htobs(0x0020);
    adv_params.max_interval = htobs(0x0040);
    adv_params.advtype = 0x00;
    adv_params.own_bdaddr_type = 0x00;
    adv_params.chan_map = 0x07;
    
    memset(&rq, 0, sizeof(rq));
    rq.ogf = OGF_LE_CTL;
    rq.ocf = OCF_LE_SET_ADVERTISING_PARAMETERS;
    rq.cparam = &adv_params;
    rq.clen = LE_SET_ADVERTISING_PARAMETERS_CP_SIZE;
    rq.rparam = &status;
    rq.rlen = 1;
    
    if (hci_send_req(dd, &rq, 1000) < 0) {
        perror("设置广播参数失败");
        hci_close_dev(dd);
        return -1;
    }
    
    uint8_t adv_data[32];
    int pos = 0;
    
    adv_data[pos++] = 2;
    adv_data[pos++] = 0x01;
    adv_data[pos++] = 0x06;
    
    int name_len = strlen(device_name);
    adv_data[pos++] = name_len + 1;
    adv_data[pos++] = 0x09;
    memcpy(&adv_data[pos], device_name, name_len);
    pos += name_len;
    
    adv_data[pos++] = 3;
    adv_data[pos++] = 0x03;
    adv_data[pos++] = UUID_UART_SERVICE_DEFAULT & 0xFF;
    adv_data[pos++] = (UUID_UART_SERVICE_DEFAULT >> 8) & 0xFF;
    
    le_set_advertising_data_cp adv_data_cp;
    memset(&adv_data_cp, 0, sizeof(adv_data_cp));
    adv_data_cp.length = pos;
    memcpy(adv_data_cp.data, adv_data, pos);
    
    memset(&rq, 0, sizeof(rq));
    rq.ogf = OGF_LE_CTL;
    rq.ocf = OCF_LE_SET_ADVERTISING_DATA;
    rq.cparam = &adv_data_cp;
    rq.clen = LE_SET_ADVERTISING_DATA_CP_SIZE;
    rq.rparam = &status;
    rq.rlen = 1;
    
    if (hci_send_req(dd, &rq, 1000) < 0) {
        perror("设置广播数据失败");
        hci_close_dev(dd);
        return -1;
    }
    
    if (hci_le_set_advertise_enable(dd, 1, 1000) < 0) {
        perror("开启广播失败");
        hci_close_dev(dd);
        return -1;
    }
    
    printf("[广播] BLE广播已开启\n");
    hci_close_dev(dd);
    return 0;
}

/* 主机模式：连接从机 */
static int master_connect(int dev_id, const char *mac)
{
    int dd;
    bdaddr_t dst_addr;
    
    /* 解析MAC地址 */
    if (str2ba(mac, &dst_addr) < 0) {
        printf("[错误] 无效的MAC地址: %s\n", mac);
        return -1;
    }
    
    /* 创建socket */
    client_fd = socket(PF_BLUETOOTH, SOCK_SEQPACKET, BTPROTO_L2CAP);
    if (client_fd < 0) {
        perror("socket");
        return -1;
    }
    
    /* 设置本地地址 */
    struct sockaddr_l2 local_addr;
    memset(&local_addr, 0, sizeof(local_addr));
    local_addr.l2_family = AF_BLUETOOTH;
    local_addr.l2_cid = htobs(ATT_CID);
    local_addr.l2_bdaddr_type = BDADDR_LE_PUBLIC;
    
    if (bind(client_fd, (struct sockaddr *)&local_addr, sizeof(local_addr)) < 0) {
        perror("bind");
        close(client_fd);
        client_fd = -1;
        return -1;
    }
    
    /* 设置目标地址 */
    struct sockaddr_l2 remote_addr;
    memset(&remote_addr, 0, sizeof(remote_addr));
    remote_addr.l2_family = AF_BLUETOOTH;
    remote_addr.l2_cid = htobs(ATT_CID);
    bacpy(&remote_addr.l2_bdaddr, &dst_addr);
    remote_addr.l2_bdaddr_type = BDADDR_LE_PUBLIC;  /* 可能需要改成 BDADDR_LE_RANDOM */
    
    printf("[主机] 正在连接 %s ...\n", mac);
    
    if (connect(client_fd, (struct sockaddr *)&remote_addr, sizeof(remote_addr)) < 0) {
        /* 尝试随机地址 */
        remote_addr.l2_bdaddr_type = BDADDR_LE_RANDOM;
        if (connect(client_fd, (struct sockaddr *)&remote_addr, sizeof(remote_addr)) < 0) {
            perror("connect");
            close(client_fd);
            client_fd = -1;
            return -1;
        }
    }
    
    printf("[主机] 已连接到 %s\n", mac);
    
    /* 添加数据监听 */
    client_channel = g_io_channel_unix_new(client_fd);
    g_io_add_watch(client_channel, G_IO_IN | G_IO_HUP | G_IO_ERR | G_IO_NVAL,
                   client_data_callback, NULL);
    
    /* 开始MTU协商 */
    master_send_mtu_request();
    
    return 0;
}

/* 信号处理 */
static void signal_handler(int sig)
{
    printf("\n正在停止...\n");
    if (main_loop)
        g_main_loop_quit(main_loop);
}

/* ======================= 主函数 ======================= */

int main(int argc, char *argv[])
{
    int dev_id;
    char input[256];
    
    printf("========================================\n");
    printf("RK3399 BLE 双模式透传程序\n");
    printf("========================================\n");
    printf("\n请选择模式:\n");
    printf("  1. 从机模式 (等待主机连接)\n");
    printf("  2. 主机模式 (主动连接从机)\n");
    printf("\n请输入 (1/2): ");
    fflush(stdout);
    
    if (fgets(input, sizeof(input), stdin) == NULL) {
        return 1;
    }
    
    if (input[0] == '2') {
        run_mode = MODE_MASTER;
        printf("\n[模式] 主机模式\n");
        printf("----------------------------------------\n");
        
        /* 输入MAC地址 */
        printf("请输入从机MAC地址 (格式 XX:XX:XX:XX:XX:XX): ");
        fflush(stdout);
        if (fgets(input, sizeof(input), stdin) == NULL) {
            return 1;
        }
        input[strcspn(input, "\n")] = '\0';
        strncpy(target_mac, input, sizeof(target_mac) - 1);
        
        /* 询问是否修改UUID */
        printf("\n当前目标UUID: Service=0x%04X, Char=0x%04X\n", 
               target_service_uuid, target_char_uuid);
        printf("是否修改? (y/n): ");
        fflush(stdout);
        if (fgets(input, sizeof(input), stdin) == NULL) {
            return 1;
        }
        
        if (input[0] == 'y' || input[0] == 'Y') {
            printf("请输入Service UUID (16进制, 如 FFE0): ");
            fflush(stdout);
            if (fgets(input, sizeof(input), stdin) != NULL) {
                unsigned int uuid;
                if (sscanf(input, "%x", &uuid) == 1) {
                    target_service_uuid = (uint16_t)uuid;
                }
            }
            
            printf("请输入Characteristic UUID (16进制, 如 FFE1): ");
            fflush(stdout);
            if (fgets(input, sizeof(input), stdin) != NULL) {
                unsigned int uuid;
                if (sscanf(input, "%x", &uuid) == 1) {
                    target_char_uuid = (uint16_t)uuid;
                }
            }
        }
        
        printf("\n----------------------------------------\n");
        printf("目标设备: %s\n", target_mac);
        printf("Service UUID: 0x%04X\n", target_service_uuid);
        printf("Characteristic UUID: 0x%04X\n", target_char_uuid);
        printf("----------------------------------------\n\n");
        
    } else {
        run_mode = MODE_SLAVE;
        printf("\n[模式] 从机模式\n");
        printf("Service UUID: 0x%04X\n", UUID_UART_SERVICE_DEFAULT);
        printf("Characteristic UUID: 0x%04X\n", UUID_UART_CHAR_DEFAULT);
    }
    
    /* 获取蓝牙设备 */
    dev_id = hci_get_route(NULL);
    if (dev_id < 0) {
        perror("找不到蓝牙设备");
        return 1;
    }
    
    printf("[初始化] 使用蓝牙设备: hci%d\n", dev_id);
    
    /* 设置信号处理 */
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    /* 创建主循环 */
    main_loop = g_main_loop_new(NULL, FALSE);
    
    if (run_mode == MODE_SLAVE) {
        /* 从机模式 */
        if (setup_advertising(dev_id) < 0) {
            return 1;
        }
        
        server_fd = socket(PF_BLUETOOTH, SOCK_SEQPACKET, BTPROTO_L2CAP);
        if (server_fd < 0) {
            perror("socket");
            return 1;
        }
        
        struct sockaddr_l2 addr;
        memset(&addr, 0, sizeof(addr));
        addr.l2_family = AF_BLUETOOTH;
        addr.l2_cid = htobs(ATT_CID);
        addr.l2_bdaddr_type = BDADDR_LE_PUBLIC;
        
        if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
            perror("bind");
            close(server_fd);
            return 1;
        }
        
        if (listen(server_fd, 1) < 0) {
            perror("listen");
            close(server_fd);
            return 1;
        }
        
        printf("[监听] 等待主机连接...\n");
        printf("输入文字并回车可发送数据给主机\n");
        printf("========================================\n");
        
        GIOChannel *server_channel = g_io_channel_unix_new(server_fd);
        g_io_add_watch(server_channel, G_IO_IN, server_accept_callback, NULL);
        
    } else {
        /* 主机模式 */
        if (master_connect(dev_id, target_mac) < 0) {
            return 1;
        }
    }
    
    /* 添加标准输入监听 */
    GIOChannel *stdin_channel = g_io_channel_unix_new(STDIN_FILENO);
    g_io_add_watch(stdin_channel, G_IO_IN, stdin_callback, NULL);
    
    /* 运行主循环 */
    g_main_loop_run(main_loop);
    
    /* 清理 */
    if (client_fd >= 0)
        close(client_fd);
    if (server_fd >= 0)
        close(server_fd);
    g_main_loop_unref(main_loop);
    
    printf("程序已停止\n");
    return 0;
}
