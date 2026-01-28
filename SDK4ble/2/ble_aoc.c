/**
 * BLE AOC 动态链接库 - 实现文件
 * 
 * 提供BLE UART透传功能，支持ACR-VFOS协议
 */

#include "ble_aoc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <pthread.h>
#include <bluetooth/bluetooth.h>
#include <bluetooth/hci.h>
#include <bluetooth/hci_lib.h>
#include <bluetooth/l2cap.h>

/* ======================= 内部常量定义 ======================= */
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

/* 从机模式 - 属性表句柄 */
#define HANDLE_UART_SERVICE       0x0001
#define HANDLE_UART_CHAR_DECL     0x0002
#define HANDLE_UART_CHAR_VALUE    0x0003
#define HANDLE_UART_CCC           0x0004
#define HANDLE_MAX                0x0004

/* 协议标识 */
#define PROTOCOL_FLAG       0x7e
#define PROTOCOL_ESCAPE     0x7d
#define PROTOCOL_ESCAPE_7E  0x02
#define PROTOCOL_ESCAPE_7D  0x01

/* 接收缓冲区大小 */
#define RECV_BUFFER_SIZE    4096

/* ======================= 内部全局变量 ======================= */
static int g_run_mode = BLE_AOC_MODE_SLAVE;
static int g_server_fd = -1;
static int g_client_fd = -1;
static uint16_t g_mtu = 23;
static uint16_t g_ccc_value = 0;
static uint8_t g_uart_value[BLE_AOC_MAX_MTU];
static int g_uart_value_len = 0;
static char g_device_name[64] = "BLE-AOC";
static int g_debug_enabled = 0;
static int g_connected = 0;

/* 主机模式专用变量 */
static char g_target_mac[18] = {0};
static uint16_t g_target_service_uuid = 0xFFE0;
static uint16_t g_target_char_uuid = 0xFFE1;
static uint16_t g_discovered_char_handle = 0;
static uint16_t g_discovered_ccc_handle = 0;
static uint16_t g_discovered_service_start = 0;
static uint16_t g_discovered_service_end = 0;
static uint16_t g_last_service_end = 0;
static int g_discovery_state = 0;

/* 回调函数 */
static ble_aoc_connect_cb g_connect_cb = NULL;
static ble_aoc_receive_cb g_receive_cb = NULL;

/* 接收缓冲区 */
static uint8_t g_recv_buffer[RECV_BUFFER_SIZE];
static int g_recv_buffer_len = 0;
static pthread_mutex_t g_recv_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_recv_cond = PTHREAD_COND_INITIALIZER;

/* 解包用的静态缓冲区 */
static uint8_t g_unpack_body_buffer[BLE_AOC_PROTOCOL_BUF];

/* ======================= 调试输出宏 ======================= *///宏代表死值，编译完之后直接就在代码内部把所有数字都替换过去，不占用ram。但是全局变量是需要改变的
#define DEBUG_PRINT(fmt, ...) \
    do { if (g_debug_enabled) fprintf(stderr, "[BLE_AOC] " fmt "\n", ##__VA_ARGS__); } while(0)

/* ======================= 内部辅助函数 ======================= */

static int safe_write(int fd, const void *buf, size_t count)
{
    ssize_t ret = write(fd, buf, count);
    if (ret < 0) {
        DEBUG_PRINT("写入失败: %s", strerror(errno));
    }
    return ret;
}

static int send_att_response(int fd, uint8_t *data, int len)
{
    return safe_write(fd, data, len);
}

static void send_error_response(int fd, uint8_t opcode, uint16_t handle, uint8_t error)
{
    uint8_t buf[5];
    buf[0] = ATT_OP_ERROR_RSP;
    buf[1] = opcode;
    buf[2] = handle & 0xFF;
    buf[3] = (handle >> 8) & 0xFF;
    buf[4] = error;
    send_att_response(fd, buf, 5);
    DEBUG_PRINT("发送错误响应: opcode=0x%02X, handle=0x%04X, error=0x%02X", opcode, handle, error);
}

/* ======================= 协议辅助函数 ======================= */

static int is_hex_char(char c)
{
    return (c >= '0' && c <= '9') ||
           (c >= 'A' && c <= 'F') ||
           (c >= 'a' && c <= 'f');
}

static uint8_t hex_char_to_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return 0;
}

static int is_acr_vfos_protocol(const uint8_t *data, int len)
{
    if (len < 15) return 0;
    if (data[0] == PROTOCOL_FLAG && data[len - 1] == PROTOCOL_FLAG) return 1;
    return 0;
}

static int is_ascii_hex_protocol(const uint8_t* data, int len)
{
    if (len < 30) return 0;
    if (len % 2 != 0) return 0;
    if (!(data[0] == '7' && (data[1] == 'E' || data[1] == 'e'))) return 0;
    if (!(data[len - 2] == '7' && (data[len - 1] == 'E' || data[len - 1] == 'e'))) return 0;
    for (int i = 0; i < len; i++) {
        if (!is_hex_char(data[i])) return 0;
    }
    return 1;
}

static int ascii_hex_to_binary(const uint8_t* input, int input_len, uint8_t* output, int output_max)
{
    if (input_len % 2 != 0) return -1;
    int out_len = input_len / 2;
    if (out_len > output_max) return -1;
    for (int i = 0; i < out_len; i++) {
        char hi = input[i * 2];
        char lo = input[i * 2 + 1];
        if (!is_hex_char(hi) || !is_hex_char(lo)) return -1;
        output[i] = (hex_char_to_val(hi) << 4) | hex_char_to_val(lo);
    }
    return out_len;
}

static int protocol_unescape(const uint8_t *input, int input_len, uint8_t *output, int output_max)
{
    int out_pos = 0;
    int i = 0;
    
    while (i < input_len && out_pos < output_max) {
        if (input[i] == PROTOCOL_ESCAPE) {
            if (i + 1 >= input_len) return -1;
            if (input[i + 1] == PROTOCOL_ESCAPE_7E) {
                output[out_pos++] = PROTOCOL_FLAG;
                i += 2;
            } else if (input[i + 1] == PROTOCOL_ESCAPE_7D) {
                output[out_pos++] = PROTOCOL_ESCAPE;
                i += 2;
            } else {
                return -1;
            }
        } else {
            output[out_pos++] = input[i++];
        }
    }
    return out_pos;
}

static int protocol_escape(const uint8_t *input, int input_len, uint8_t *output, int output_max)
{
    int out_pos = 0;
    
    for (int i = 0; i < input_len; i++) {
        if (input[i] == PROTOCOL_FLAG) {
            if (out_pos + 2 > output_max) return -1;
            output[out_pos++] = PROTOCOL_ESCAPE;
            output[out_pos++] = PROTOCOL_ESCAPE_7E;
        } else if (input[i] == PROTOCOL_ESCAPE) {
            if (out_pos + 2 > output_max) return -1;
            output[out_pos++] = PROTOCOL_ESCAPE;
            output[out_pos++] = PROTOCOL_ESCAPE_7D;
        } else {
            if (out_pos + 1 > output_max) return -1;
            output[out_pos++] = input[i];
        }
    }
    return out_pos;
}

static uint8_t calculate_checksum(const uint8_t *data, int len)//异或操作判断是否
{
    uint8_t checksum = 0;
    for (int i = 0; i < len; i++) {
        checksum ^= data[i];
    }
    return checksum;
}

/* ======================= 从机模式ATT处理函数 ======================= */

static void handle_mtu_request(int fd, uint8_t *data, int len)
{
    if (len < 3) {
        send_error_response(fd, ATT_OP_MTU_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }
    
    uint16_t client_mtu = data[1] | (data[2] << 8);
    g_mtu = (client_mtu < BLE_AOC_MAX_MTU) ? client_mtu : BLE_AOC_MAX_MTU;
    
    uint8_t rsp[3];
    rsp[0] = ATT_OP_MTU_RSP;
    rsp[1] = g_mtu & 0xFF;
    rsp[2] = (g_mtu >> 8) & 0xFF;
    send_att_response(fd, rsp, 3);
    
    DEBUG_PRINT("MTU协商: %d", g_mtu);
}

static void handle_read_by_group_type(int fd, uint8_t *data, int len)
{
    if (len < 7) {
        send_error_response(fd, ATT_OP_READ_BY_GROUP_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }
    
    uint16_t start_handle = data[1] | (data[2] << 8);
    uint16_t end_handle = data[3] | (data[4] << 8);
    uint16_t uuid = data[5] | (data[6] << 8);
    
    DEBUG_PRINT("Read By Group Type: start=0x%04X, end=0x%04X, uuid=0x%04X", 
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
        rsp[6] = g_target_service_uuid & 0xFF;
        rsp[7] = (g_target_service_uuid >> 8) & 0xFF;
        send_att_response(fd, rsp, 8);
    } else {
        send_error_response(fd, ATT_OP_READ_BY_GROUP_REQ, start_handle, ATT_ERR_ATTR_NOT_FOUND);
    }
}

static void handle_read_by_type(int fd, uint8_t *data, int len)
{
    if (len < 7) {
        send_error_response(fd, ATT_OP_READ_BY_TYPE_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }
    
    uint16_t start_handle = data[1] | (data[2] << 8);
    uint16_t end_handle = data[3] | (data[4] << 8);
    uint16_t uuid = data[5] | (data[6] << 8);
    
    DEBUG_PRINT("Read By Type: start=0x%04X, end=0x%04X, uuid=0x%04X", 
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
            rsp[7] = g_target_char_uuid & 0xFF;
            rsp[8] = (g_target_char_uuid >> 8) & 0xFF;
            send_att_response(fd, rsp, 9);
            return;
        }
    }
    
    send_error_response(fd, ATT_OP_READ_BY_TYPE_REQ, start_handle, ATT_ERR_ATTR_NOT_FOUND);
}

static void handle_find_info(int fd, uint8_t *data, int len)
{
    if (len < 5) {
        send_error_response(fd, ATT_OP_FIND_INFO_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }
    
    uint16_t start_handle = data[1] | (data[2] << 8);
    uint16_t end_handle = data[3] | (data[4] << 8);
    
    DEBUG_PRINT("Find Info: start=0x%04X, end=0x%04X", start_handle, end_handle);
    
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
                uuid = g_target_char_uuid;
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
            break;
        }
    }
    
    if (!found) {
        send_error_response(fd, ATT_OP_FIND_INFO_REQ, start_handle, ATT_ERR_ATTR_NOT_FOUND);
        return;
    }
    
    send_att_response(fd, rsp, pos);
}

static void handle_read(int fd, uint8_t *data, int len)
{
    if (len < 3) {
        send_error_response(fd, ATT_OP_READ_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }
    
    uint16_t handle = data[1] | (data[2] << 8);
    
    DEBUG_PRINT("Read请求: handle=0x%04X", handle);
    
    uint8_t rsp[256];
    int pos = 0;
    rsp[pos++] = ATT_OP_READ_RSP;
    
    switch (handle) {
        case HANDLE_UART_SERVICE:
            rsp[pos++] = g_target_service_uuid & 0xFF;
            rsp[pos++] = (g_target_service_uuid >> 8) & 0xFF;
            break;
            
        case HANDLE_UART_CHAR_DECL:
            rsp[pos++] = 0x1E;
            rsp[pos++] = HANDLE_UART_CHAR_VALUE & 0xFF;
            rsp[pos++] = (HANDLE_UART_CHAR_VALUE >> 8) & 0xFF;
            rsp[pos++] = g_target_char_uuid & 0xFF;
            rsp[pos++] = (g_target_char_uuid >> 8) & 0xFF;
            break;
            
        case HANDLE_UART_CHAR_VALUE:
            if (g_uart_value_len > 0) {
                memcpy(&rsp[pos], g_uart_value, g_uart_value_len);
                pos += g_uart_value_len;
            }
            break;
            
        case HANDLE_UART_CCC:
            rsp[pos++] = g_ccc_value & 0xFF;
            rsp[pos++] = (g_ccc_value >> 8) & 0xFF;
            break;
            
        default:
            send_error_response(fd, ATT_OP_READ_REQ, handle, ATT_ERR_INVALID_HANDLE);
            return;
    }
    
    send_att_response(fd, rsp, pos);
}

static void process_received_data(const uint8_t *value, int value_len)
{
    uint8_t binary_data[BLE_AOC_PROTOCOL_BUF];
    int binary_len = 0;
    
    /* 存储到接收缓冲区 */
    pthread_mutex_lock(&g_recv_mutex);
    if (g_recv_buffer_len + value_len <= RECV_BUFFER_SIZE) {
        memcpy(&g_recv_buffer[g_recv_buffer_len], value, value_len);
        g_recv_buffer_len += value_len;
        pthread_cond_signal(&g_recv_cond);
    }
    pthread_mutex_unlock(&g_recv_mutex);
    
    /* 调用用户回调 */
    if (g_receive_cb) {
        g_receive_cb(value, value_len);
    }
    
    /* 调试输出 */
    if (g_debug_enabled) {
        if (is_acr_vfos_protocol(value, value_len)) {
            DEBUG_PRINT("检测到二进制协议格式");
        } else if (is_ascii_hex_protocol(value, value_len)) {
            DEBUG_PRINT("检测到ASCII十六进制格式");
            binary_len = ascii_hex_to_binary(value, value_len, binary_data, sizeof(binary_data));
            if (binary_len > 0 && is_acr_vfos_protocol(binary_data, binary_len)) {
                DEBUG_PRINT("ASCII转二进制后为协议数据");
            }
        } else {
            /* 普通数据 */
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
                DEBUG_PRINT("接收文本: %.*s", value_len, value);
            } else {
                DEBUG_PRINT("接收二进制数据: %d字节", value_len);
            }
        }
    }
}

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

    DEBUG_PRINT("Write请求: handle=0x%04X, len=%d", handle, value_len);

    switch (handle) {
    case HANDLE_UART_CHAR_VALUE:
        memcpy(g_uart_value, value, value_len);
        g_uart_value_len = value_len;
        process_received_data(value, value_len);
        break;

    case HANDLE_UART_CCC:
        if (value_len >= 2) {
            g_ccc_value = value[0] | (value[1] << 8);
            if (g_ccc_value & 0x01) {
                DEBUG_PRINT("主机已订阅通知");
            } else {
                DEBUG_PRINT("主机已取消订阅");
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

static void handle_att_pdu_slave(int fd, uint8_t *data, int len)
{
    if (len < 1) return;
    
    uint8_t opcode = data[0];
    
    DEBUG_PRINT("收到ATT包: opcode=0x%02X, len=%d", opcode, len);
    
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
            DEBUG_PRINT("未知ATT操作码: 0x%02X", opcode);
            send_error_response(fd, opcode, 0, ATT_ERR_UNLIKELY);
            break;
    }
}

/* ======================= 主机模式函数 ======================= */

static void master_send_mtu_request(void)
{
    uint8_t buf[3];
    buf[0] = ATT_OP_MTU_REQ;
    buf[1] = BLE_AOC_MAX_MTU & 0xFF;
    buf[2] = (BLE_AOC_MAX_MTU >> 8) & 0xFF;
    safe_write(g_client_fd, buf, 3);
    DEBUG_PRINT("发送MTU请求: %d", BLE_AOC_MAX_MTU);
}

static void master_discover_services(uint16_t start_handle)
{
    uint8_t buf[7];
    buf[0] = ATT_OP_READ_BY_GROUP_REQ;
    buf[1] = start_handle & 0xFF;
    buf[2] = (start_handle >> 8) & 0xFF;
    buf[3] = 0xFF;
    buf[4] = 0xFF;
    buf[5] = UUID_PRIMARY_SERVICE & 0xFF;
    buf[6] = (UUID_PRIMARY_SERVICE >> 8) & 0xFF;
    safe_write(g_client_fd, buf, 7);
    DEBUG_PRINT("发送服务发现请求 (从0x%04X开始)", start_handle);
}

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
    safe_write(g_client_fd, buf, 7);
    DEBUG_PRINT("发送特征值发现请求: 0x%04X-0x%04X", start, end);
}

static void master_find_info(uint16_t start, uint16_t end)
{
    uint8_t buf[5];
    buf[0] = ATT_OP_FIND_INFO_REQ;
    buf[1] = start & 0xFF;
    buf[2] = (start >> 8) & 0xFF;
    buf[3] = end & 0xFF;
    buf[4] = (end >> 8) & 0xFF;
    safe_write(g_client_fd, buf, 5);
    DEBUG_PRINT("发送Find Info请求: 0x%04X-0x%04X", start, end);
}

static void master_subscribe_notifications(void)
{
    if (g_discovered_ccc_handle == 0) {
        DEBUG_PRINT("未找到CCC handle");
        return;
    }
    
    uint8_t buf[5];
    buf[0] = ATT_OP_WRITE_REQ;
    buf[1] = g_discovered_ccc_handle & 0xFF;
    buf[2] = (g_discovered_ccc_handle >> 8) & 0xFF;
    buf[3] = 0x01;
    buf[4] = 0x00;
    safe_write(g_client_fd, buf, 5);
    DEBUG_PRINT("订阅通知: CCC handle=0x%04X", g_discovered_ccc_handle);
}

static void handle_att_pdu_master(int fd, uint8_t *data, int len)
{
    (void)fd; /* 避免未使用参数警告，函数内部主要使用全局 g_client_fd */
    if (len < 1) return;
    
    uint8_t opcode = data[0];
    
    DEBUG_PRINT("收到ATT响应: opcode=0x%02X, len=%d", opcode, len);
    
    switch (opcode) {
        case ATT_OP_MTU_RSP:
            if (len >= 3) {
                g_mtu = data[1] | (data[2] << 8);
                DEBUG_PRINT("MTU协商完成: %d", g_mtu);
                g_discovery_state = 1;
                g_last_service_end = 0;
                master_discover_services(0x0001);
            }
            break;
            
        case ATT_OP_MTU_REQ:
            if (len >= 3) {
                uint16_t slave_mtu = data[1] | (data[2] << 8);
                g_mtu = (slave_mtu < BLE_AOC_MAX_MTU) ? slave_mtu : BLE_AOC_MAX_MTU;
                uint8_t rsp[3];
                rsp[0] = ATT_OP_MTU_RSP;
                rsp[1] = g_mtu & 0xFF;
                rsp[2] = (g_mtu >> 8) & 0xFF;
                safe_write(g_client_fd, rsp, 3);
                DEBUG_PRINT("回复从机MTU请求: %d", g_mtu);
            }
            break;
            
        case ATT_OP_READ_BY_GROUP_RSP:
            if (len >= 4) {
                uint8_t record_len = data[1];
                int num_records = (len - 2) / record_len;
                int found_target = 0;
                
                DEBUG_PRINT("服务发现响应: %d 个服务", num_records);
                
                for (int i = 0; i < num_records; i++) {
                    int offset = 2 + i * record_len;
                    uint16_t start = data[offset] | (data[offset + 1] << 8);
                    uint16_t end = data[offset + 2] | (data[offset + 3] << 8);
                    uint16_t uuid = data[offset + 4] | (data[offset + 5] << 8);
                    
                    DEBUG_PRINT("服务 %d: UUID=0x%04X, handles=0x%04X-0x%04X", 
                               i + 1, uuid, start, end);
                    
                    g_last_service_end = end;
                    
                    if (uuid == g_target_service_uuid) {
                        DEBUG_PRINT("找到目标服务 0x%04X!", g_target_service_uuid);
                        g_discovered_service_start = start;
                        g_discovered_service_end = end;
                        found_target = 1;
                    }
                }
                
                if (found_target) {
                    g_discovery_state = 2;
                    master_discover_characteristics(g_discovered_service_start, g_discovered_service_end);
                } else if (g_last_service_end < 0xFFFF) {
                    master_discover_services(g_last_service_end + 1);
                } else {
                    DEBUG_PRINT("服务发现完成，未找到目标服务 0x%04X", g_target_service_uuid);
                }
            }
            break;
            
        case ATT_OP_READ_BY_TYPE_RSP:
            if (len >= 9 && data[1] == 7) {
                uint16_t value_handle = data[5] | (data[6] << 8);
                uint16_t uuid = data[7] | (data[8] << 8);
                
                DEBUG_PRINT("发现特征值: UUID=0x%04X, value_handle=0x%04X", uuid, value_handle);
                
                if (uuid == g_target_char_uuid) {
                    DEBUG_PRINT("找到目标特征值 0x%04X!", g_target_char_uuid);
                    g_discovered_char_handle = value_handle;
                    g_discovery_state = 3;
                    master_find_info(value_handle + 1, value_handle + 1);
                }
            }
            break;
            
        case ATT_OP_FIND_INFO_RSP:
            if (len >= 6 && data[1] == 0x01) {
                uint16_t handle = data[2] | (data[3] << 8);
                uint16_t uuid = data[4] | (data[5] << 8);
                
                DEBUG_PRINT("Find Info: handle=0x%04X, uuid=0x%04X", handle, uuid);
                
                if (uuid == UUID_CCC_DESC) {
                    g_discovered_ccc_handle = handle;
                    DEBUG_PRINT("找到CCC描述符: handle=0x%04X", handle);
                    g_discovery_state = 4;
                    master_subscribe_notifications();
                }
            }
            break;
            
        case ATT_OP_WRITE_RSP:
            DEBUG_PRINT("写入成功");
            if (g_discovery_state == 4) {
                g_discovery_state = 5;
                g_connected = 1;
                DEBUG_PRINT("连接就绪! 可以开始收发数据");
                if (g_connect_cb) {
                    g_connect_cb(1, g_target_mac);
                }
            }
            break;
            
        case ATT_OP_HANDLE_NOTIFY:
            if (len >= 3) {
                int data_len = len - 3;
                DEBUG_PRINT("收到通知: %d字节", data_len);
                process_received_data(&data[3], data_len);
            }
            break;
            
        case ATT_OP_ERROR_RSP:
            if (len >= 5) {
                uint8_t req_opcode = data[1];
                uint8_t error = data[4];
                DEBUG_PRINT("错误响应: req=0x%02X, error=0x%02X", req_opcode, error);
                
                if (error == ATT_ERR_ATTR_NOT_FOUND) {
                    if (req_opcode == ATT_OP_READ_BY_GROUP_REQ && g_discovery_state == 1) {
                        DEBUG_PRINT("服务发现完成，未找到目标服务");
                    } else if (req_opcode == ATT_OP_FIND_INFO_REQ && g_discovery_state == 3) {
                        g_discovery_state = 5;
                        g_connected = 1;
                        DEBUG_PRINT("连接就绪 (无通知功能)");
                        if (g_connect_cb) {
                            g_connect_cb(1, g_target_mac);
                        }
                    }
                }
            }
            break;
            
        default:
            DEBUG_PRINT("未处理的响应: 0x%02X", opcode);
            break;
    }
}

/* ======================= 广播设置 (从机模式) ======================= */

static int setup_advertising(int dev_id)
{
    int dd = hci_open_dev(dev_id);
    if (dd < 0) {
        return BLE_AOC_ERR_NO_DEVICE;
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
        hci_close_dev(dd);
        return BLE_AOC_ERR_CONNECT_FAILED;
    }
    
    uint8_t adv_data[32];
    int pos = 0;
    
    adv_data[pos++] = 2;
    adv_data[pos++] = 0x01;
    adv_data[pos++] = 0x06;
    
    int name_len = strlen(g_device_name);
    if (name_len > 20) name_len = 20;
    adv_data[pos++] = name_len + 1;
    adv_data[pos++] = 0x09;
    memcpy(&adv_data[pos], g_device_name, name_len);
    pos += name_len;
    
    adv_data[pos++] = 3;
    adv_data[pos++] = 0x03;
    adv_data[pos++] = g_target_service_uuid & 0xFF;
    adv_data[pos++] = (g_target_service_uuid >> 8) & 0xFF;
    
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
        hci_close_dev(dd);
        return BLE_AOC_ERR_CONNECT_FAILED;
    }
    
    if (hci_le_set_advertise_enable(dd, 1, 1000) < 0) {
        hci_close_dev(dd);
        return BLE_AOC_ERR_CONNECT_FAILED;
    }
    
    DEBUG_PRINT("BLE广播已开启");
    hci_close_dev(dd);
    return BLE_AOC_SUCCESS;
}

/* ======================= API实现 ======================= */

int ble_aoc_connect(const ble_aoc_config_t *config, 
                    ble_aoc_connect_cb connect_cb,
                    ble_aoc_receive_cb receive_cb)
{
    if (!config) {
        return BLE_AOC_ERR_INVALID_PARAM;//无效参数
    }
    
    if (g_connected || g_client_fd >= 0 || g_server_fd >= 0) {
        return BLE_AOC_ERR_ALREADY_CONN;//已经连接
    }
    
    /* 保存配置 */
    g_run_mode = config->mode;
    g_target_service_uuid = config->service_uuid ? config->service_uuid : 0xFFE0;
    g_target_char_uuid = config->char_uuid ? config->char_uuid : 0xFFE1;
    g_connect_cb = connect_cb;
    g_receive_cb = receive_cb;
    
    if (config->device_name && strlen(config->device_name) > 0) {
        strncpy(g_device_name, config->device_name, sizeof(g_device_name) - 1);
        g_device_name[sizeof(g_device_name) - 1] = '\0';
    }
    
    /* 获取蓝牙设备 */
    int dev_id = hci_get_route(NULL);
    if (dev_id < 0) {
        return BLE_AOC_ERR_NO_DEVICE;//未找到蓝牙设备
    }
    
    DEBUG_PRINT("使用蓝牙设备: hci%d", dev_id);
    
    if (g_run_mode == BLE_AOC_MODE_SLAVE) {//从机模式 (等待连接) 
        /* 从机模式 */
        int ret = setup_advertising(dev_id);
        if (ret != BLE_AOC_SUCCESS) {
            return ret;
        }
        
        g_server_fd = socket(PF_BLUETOOTH, SOCK_SEQPACKET, BTPROTO_L2CAP);//PF_BLUETOOTH蓝牙协议族，SOCK_SEQPACKET有序数据包套接字，BTPROTO_L2CAP具体使用的子协议为 L2CAP
        if (g_server_fd < 0) {
            return BLE_AOC_ERR_CONNECT_FAILED;
        }
        
        struct sockaddr_l2 addr;//蓝牙专用的结构体
        memset(&addr, 0, sizeof(addr));
        addr.l2_family = AF_BLUETOOTH;
        addr.l2_cid = htobs(ATT_CID);
        addr.l2_bdaddr_type = BDADDR_LE_PUBLIC;
        
        if (bind(g_server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {//把内核索引和蓝牙专用架构连在一起
            close(g_server_fd);
            g_server_fd = -1;
            return BLE_AOC_ERR_CONNECT_FAILED;//如果小于0就代表连接失败
        }
        
        if (listen(g_server_fd, 1) < 0) {
            close(g_server_fd);
            g_server_fd = -1;
            return BLE_AOC_ERR_CONNECT_FAILED;//listen也是
        }
        //内部已经完成，对蓝牙设备的封装成socket，并完成连接listen等工作，之后如果有消息，内核会传出数据
        /* 设置非阻塞或等待连接 */
        int timeout = config->timeout_ms > 0 ? config->timeout_ms : 30000;
        
        fd_set readfds;
        struct timeval tv;
        FD_ZERO(&readfds);
        FD_SET(g_server_fd, &readfds);
        tv.tv_sec = timeout / 1000;
        tv.tv_usec = (timeout % 1000) * 1000;
        
        DEBUG_PRINT("等待主机连接...");
        
        int sel_ret = select(g_server_fd + 1, &readfds, NULL, NULL, &tv);
        if (sel_ret <= 0) {
            close(g_server_fd);
            g_server_fd = -1;
            return BLE_AOC_ERR_RECV_TIMEOUT;
        }
        
        struct sockaddr_l2 client_addr;
        socklen_t addrlen = sizeof(client_addr);
        g_client_fd = accept(g_server_fd, (struct sockaddr *)&client_addr, &addrlen);
        if (g_client_fd < 0) {
            close(g_server_fd);
            g_server_fd = -1;
            return BLE_AOC_ERR_CONNECT_FAILED;//连接失败
        }
        
        char addr_str[18];
        ba2str(&client_addr.l2_bdaddr, addr_str);
        DEBUG_PRINT("主机已连接: %s", addr_str);
        
        g_mtu = 23;
        g_ccc_value = 0;
        g_connected = 1;
        
        if (g_connect_cb) {
            g_connect_cb(1, addr_str);
        }
        
    } else {
        /* 主机模式 */
        if (strlen(config->target_mac) == 0) {
            return BLE_AOC_ERR_INVALID_PARAM;//无效参数
        }
    snprintf(g_target_mac, sizeof(g_target_mac), "%s", config->target_mac);
        
        bdaddr_t dst_addr;
        if (str2ba(g_target_mac, &dst_addr) < 0) {
            return BLE_AOC_ERR_INVALID_PARAM;//无效参数
        }
        
        g_client_fd = socket(PF_BLUETOOTH, SOCK_SEQPACKET, BTPROTO_L2CAP);
        if (g_client_fd < 0) {
            return BLE_AOC_ERR_CONNECT_FAILED;
        }
        
        struct sockaddr_l2 local_addr;
        memset(&local_addr, 0, sizeof(local_addr));
        local_addr.l2_family = AF_BLUETOOTH;
        local_addr.l2_cid = htobs(ATT_CID);
        local_addr.l2_bdaddr_type = BDADDR_LE_PUBLIC;
        
        if (bind(g_client_fd, (struct sockaddr *)&local_addr, sizeof(local_addr)) < 0) {
            close(g_client_fd);
            g_client_fd = -1;
            return BLE_AOC_ERR_CONNECT_FAILED;
        }
        
        struct sockaddr_l2 remote_addr;
        memset(&remote_addr, 0, sizeof(remote_addr));
        remote_addr.l2_family = AF_BLUETOOTH;
        remote_addr.l2_cid = htobs(ATT_CID);
        bacpy(&remote_addr.l2_bdaddr, &dst_addr);
        remote_addr.l2_bdaddr_type = BDADDR_LE_PUBLIC;
        
        DEBUG_PRINT("正在连接 %s ...", g_target_mac);
        
        if (connect(g_client_fd, (struct sockaddr *)&remote_addr, sizeof(remote_addr)) < 0) {
            remote_addr.l2_bdaddr_type = BDADDR_LE_RANDOM;
            if (connect(g_client_fd, (struct sockaddr *)&remote_addr, sizeof(remote_addr)) < 0) {
                close(g_client_fd);
                g_client_fd = -1;
                return BLE_AOC_ERR_CONNECT_FAILED;
            }
        }
        
        DEBUG_PRINT("已连接到 %s", g_target_mac);
        
        /* 开始MTU协商和服务发现 */
        master_send_mtu_request();
        
        /* 等待服务发现完成 */
        int timeout = config->timeout_ms > 0 ? config->timeout_ms : 10000;
        int elapsed = 0;//已经过去的时间
        while (g_discovery_state < 5 && elapsed < timeout) {//只要状态还没到 5 (连接完成)，且时间没超标，就一直循环
            ble_aoc_process_events(100); //等待 100ms轮询等待机制
            elapsed += 100;
        }
        
        if (g_discovery_state < 5) {
            close(g_client_fd);
            g_client_fd = -1;
            return BLE_AOC_ERR_DISCOVERY;
        }
    }
    
    return BLE_AOC_SUCCESS;
}

int ble_aoc_send(const uint8_t *data, int len)
{
    if (!data || len <= 0) {
        return BLE_AOC_ERR_INVALID_PARAM;//无效参数
    }
    
    if (g_client_fd < 0) {
        return BLE_AOC_ERR_NOT_CONNECTED;//未连接
    }
    
    uint8_t buf[BLE_AOC_MAX_MTU];
    int max_payload = g_mtu - 3;
    int sent = 0;
    //循环发送
    while (sent < len) {
        int chunk = (len - sent < max_payload) ? (len - sent) : max_payload;
        
        if (g_run_mode == BLE_AOC_MODE_SLAVE) {
            /* 从机模式: 发送通知 */
            if (!(g_ccc_value & 0x01)) {
                DEBUG_PRINT("主机未订阅通知");
                return BLE_AOC_ERR_SEND_FAILED;
            }
            
            buf[0] = ATT_OP_HANDLE_NOTIFY;
            buf[1] = HANDLE_UART_CHAR_VALUE & 0xFF;
            buf[2] = (HANDLE_UART_CHAR_VALUE >> 8) & 0xFF;
            memcpy(&buf[3], data + sent, chunk);
            
            if (write(g_client_fd, buf, 3 + chunk) <= 0) {
                return BLE_AOC_ERR_SEND_FAILED;
            }
        } else {
            /* 主机模式: 写入特征值 */
            if (g_discovered_char_handle == 0) {
                return BLE_AOC_ERR_NOT_CONNECTED;
            }
            
            buf[0] = ATT_OP_WRITE_CMD;
            buf[1] = g_discovered_char_handle & 0xFF;
            buf[2] = (g_discovered_char_handle >> 8) & 0xFF;
            memcpy(&buf[3], data + sent, chunk);
            
            if (write(g_client_fd, buf, 3 + chunk) <= 0) {
                return BLE_AOC_ERR_SEND_FAILED;
            }
        }
        
        sent += chunk;
    }
    
    DEBUG_PRINT("发送 %d 字节", sent);
    return sent;
}

int ble_aoc_receive(uint8_t *buffer, int buffer_size, int timeout_ms)
{
    if (!buffer || buffer_size <= 0) {
        return BLE_AOC_ERR_INVALID_PARAM;//无效参数
    }
    
    if (g_client_fd < 0) {
        return BLE_AOC_ERR_NOT_CONNECTED;
    }
    
    /* 先检查缓冲区 */
    pthread_mutex_lock(&g_recv_mutex);
    if (g_recv_buffer_len > 0) {
        int copy_len = (g_recv_buffer_len < buffer_size) ? g_recv_buffer_len : buffer_size;
        memcpy(buffer, g_recv_buffer, copy_len);
        
        /* 移除已读取的数据 */
        if (copy_len < g_recv_buffer_len) {
            memmove(g_recv_buffer, &g_recv_buffer[copy_len], g_recv_buffer_len - copy_len);
        }
        g_recv_buffer_len -= copy_len;
        
        pthread_mutex_unlock(&g_recv_mutex);
        return copy_len;
    }
    pthread_mutex_unlock(&g_recv_mutex);
    
    /* 等待新数据 */
    if (timeout_ms == 0) {
        return 0;
    }
    
    fd_set readfds;
    struct timeval tv;
    struct timeval *ptv = NULL;
    
    FD_ZERO(&readfds);
    FD_SET(g_client_fd, &readfds);
    
    if (timeout_ms > 0) {
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        ptv = &tv;
    }
    
    int sel_ret = select(g_client_fd + 1, &readfds, NULL, NULL, ptv);
    if (sel_ret < 0) {
        return BLE_AOC_ERR_RECV_FAILED;
    }
    if (sel_ret == 0) {
        return 0;  /* 超时 */
    }
    
    /* 处理事件 */
    ble_aoc_process_events(0);
    
    /* 再次检查缓冲区 */
    pthread_mutex_lock(&g_recv_mutex);
    int copy_len = 0;
    if (g_recv_buffer_len > 0) {
        copy_len = (g_recv_buffer_len < buffer_size) ? g_recv_buffer_len : buffer_size;
        memcpy(buffer, g_recv_buffer, copy_len);
        
        if (copy_len < g_recv_buffer_len) {
            memmove(g_recv_buffer, &g_recv_buffer[copy_len], g_recv_buffer_len - copy_len);
        }
        g_recv_buffer_len -= copy_len;
    }
    pthread_mutex_unlock(&g_recv_mutex);
    
    return copy_len;
}

int ble_aoc_disconnect(void)
{
    g_connected = 0;
    g_discovery_state = 0;
    g_discovered_char_handle = 0;
    g_discovered_ccc_handle = 0;
    g_discovered_service_start = 0;
    g_discovered_service_end = 0;
    g_last_service_end = 0;
    g_ccc_value = 0;
    g_mtu = 23;
    
    if (g_client_fd >= 0) {
        close(g_client_fd);
        g_client_fd = -1;
    }
    
    if (g_server_fd >= 0) {
        close(g_server_fd);
        g_server_fd = -1;
    }
    
    /* 停止广播 */
    int dev_id = hci_get_route(NULL);
    if (dev_id >= 0) {
        int dd = hci_open_dev(dev_id);
        if (dd >= 0) {
            hci_le_set_advertise_enable(dd, 0, 1000);
            hci_close_dev(dd);
        }
    }
    
    /* 清空接收缓冲区 */
    pthread_mutex_lock(&g_recv_mutex);
    g_recv_buffer_len = 0;
    pthread_mutex_unlock(&g_recv_mutex);
    
    if (g_connect_cb) {
        g_connect_cb(0, "");
    }
    
    DEBUG_PRINT("已断开连接");
    return BLE_AOC_SUCCESS;
}

int ble_aoc_pack(uint16_t msg_id, uint16_t seq_num,
                 const uint8_t *body, int body_len,
                 uint8_t *output, int output_size)
{
    if (!output || output_size < 20) {
        return BLE_AOC_ERR_INVALID_PARAM; //无效参数
    }
    
    if (body_len > 0 && !body) {
        return BLE_AOC_ERR_INVALID_PARAM;//无效参数
    }
    
    uint8_t raw_data[BLE_AOC_PROTOCOL_BUF];
    int raw_pos = 0;
    
    /* 消息头 */
    raw_data[raw_pos++] = (msg_id >> 8) & 0xFF;
    raw_data[raw_pos++] = msg_id & 0xFF;
    raw_data[raw_pos++] = (body_len >> 8) & 0xFF;
    raw_data[raw_pos++] = body_len & 0xFF;
    
    /* 时间戳 */
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    raw_data[raw_pos++] = (tm_info->tm_year + 1900 - 2000) & 0xFF;
    raw_data[raw_pos++] = (tm_info->tm_mon + 1) & 0xFF;
    raw_data[raw_pos++] = tm_info->tm_mday & 0xFF;
    raw_data[raw_pos++] = tm_info->tm_hour & 0xFF;
    raw_data[raw_pos++] = tm_info->tm_min & 0xFF;
    raw_data[raw_pos++] = tm_info->tm_sec & 0xFF;
    
    /* 流水号 */
    raw_data[raw_pos++] = (seq_num >> 8) & 0xFF;
    raw_data[raw_pos++] = seq_num & 0xFF;
    
    /* 消息体 */
    if (body_len > 0 && body) {
        if (raw_pos + body_len >= BLE_AOC_PROTOCOL_BUF - 2) {
            return BLE_AOC_ERR_BUFFER_FULL;
        }
        memcpy(&raw_data[raw_pos], body, body_len);
        raw_pos += body_len;
    }
    
    /* 计算校验码 */
    uint8_t checksum = calculate_checksum(raw_data, raw_pos);
    raw_data[raw_pos++] = checksum;
    
    /* 转义处理 */
    uint8_t escaped_data[BLE_AOC_PROTOCOL_BUF];
    int escaped_len = protocol_escape(raw_data, raw_pos, escaped_data, sizeof(escaped_data));
    if (escaped_len < 0) {
        return BLE_AOC_ERR_PACK_FAILED;
    }
    
    /* 组装最终数据: 标识位 + 转义后数据 + 标识位 */
    if (escaped_len + 2 > output_size) {
        return BLE_AOC_ERR_BUFFER_FULL;
    }
    
    int out_pos = 0;
    output[out_pos++] = PROTOCOL_FLAG;
    memcpy(&output[out_pos], escaped_data, escaped_len);
    out_pos += escaped_len;
    output[out_pos++] = PROTOCOL_FLAG;
    
    DEBUG_PRINT("打包完成: msg_id=0x%04X, total_len=%d", msg_id, out_pos);
    return out_pos;
}

int ble_aoc_unpack(const uint8_t *data, int len, ble_aoc_message_t *message)
{
    if (!data || !message || len < 15) {
        return BLE_AOC_ERR_INVALID_PARAM;//无效参数
    }
    
    memset(message, 0, sizeof(ble_aoc_message_t));
    
    /* 检查是否需要ASCII转换 */
    const uint8_t *protocol_data = data;
    int protocol_len = len;
    uint8_t binary_buf[BLE_AOC_PROTOCOL_BUF];
    
    if (is_ascii_hex_protocol(data, len)) {
        int binary_len = ascii_hex_to_binary(data, len, binary_buf, sizeof(binary_buf));
        if (binary_len < 0) {
            return BLE_AOC_ERR_UNPACK_FAILED;
        }
        protocol_data = binary_buf;
        protocol_len = binary_len;
    }
    
    /* 检查协议格式 */
    if (!is_acr_vfos_protocol(protocol_data, protocol_len)) {
        return BLE_AOC_ERR_UNPACK_FAILED;
    }
    
    /* 去掉首尾标识位 */
    const uint8_t *inner_data = protocol_data + 1;
    int inner_len = protocol_len - 2;
    
    /* 转义还原 */
    uint8_t unescaped[BLE_AOC_PROTOCOL_BUF];
    int unescaped_len = protocol_unescape(inner_data, inner_len, unescaped, sizeof(unescaped));
    if (unescaped_len < 13) {  /* 消息头12字节 + 校验码1字节 */
        return BLE_AOC_ERR_UNPACK_FAILED;
    }
    
    /* 校验码验证 */
    uint8_t received_checksum = unescaped[unescaped_len - 1];
    uint8_t calculated_checksum = calculate_checksum(unescaped, unescaped_len - 1);
    
    if (received_checksum != calculated_checksum) {
        DEBUG_PRINT("校验错误: 接收=0x%02X, 计算=0x%02X", received_checksum, calculated_checksum);
        return BLE_AOC_ERR_CHECKSUM;
    }
    
    /* 解析消息头 */
    message->header.msg_id = (unescaped[0] << 8) | unescaped[1];
    message->header.body_len = (unescaped[2] << 8) | unescaped[3];
    message->header.year = unescaped[4];
    message->header.month = unescaped[5];
    message->header.day = unescaped[6];
    message->header.hour = unescaped[7];
    message->header.minute = unescaped[8];
    message->header.second = unescaped[9];
    message->header.seq_num = (unescaped[10] << 8) | unescaped[11];
    
    /* 提取消息体 */
    message->body_len = unescaped_len - 12 - 1;  /* 减去消息头和校验码 */
    if (message->body_len > 0) {
        if (message->body_len > (int)sizeof(g_unpack_body_buffer)) {
            message->body_len = sizeof(g_unpack_body_buffer);
        }
        memcpy(g_unpack_body_buffer, &unescaped[12], message->body_len);
        message->body = g_unpack_body_buffer;
    } else {
        message->body = NULL;
        message->body_len = 0;
    }
    
    message->checksum = received_checksum;
    message->valid = 1;
    
    DEBUG_PRINT("解包完成: msg_id=0x%04X, body_len=%d, seq=%d", 
                message->header.msg_id, message->body_len, message->header.seq_num);
    
    return BLE_AOC_SUCCESS;
}

/* ======================= 辅助函数实现 ======================= */

int ble_aoc_is_connected(void)
{
    return g_connected;
}

int ble_aoc_get_mtu(void)
{
    return g_mtu;
}

const char* ble_aoc_strerror(int error_code)
{
    switch (error_code) {
        case BLE_AOC_SUCCESS:           return "成功";
        case BLE_AOC_ERR_INVALID_PARAM: return "无效参数";
        case BLE_AOC_ERR_NOT_CONNECTED: return "未连接";
        case BLE_AOC_ERR_ALREADY_CONN:  return "已经连接";
        case BLE_AOC_ERR_CONNECT_FAILED:return "连接失败";
        case BLE_AOC_ERR_SEND_FAILED:   return "发送失败";
        case BLE_AOC_ERR_RECV_TIMEOUT:  return "接收超时";
        case BLE_AOC_ERR_RECV_FAILED:   return "接收失败";
        case BLE_AOC_ERR_PACK_FAILED:   return "打包失败";
        case BLE_AOC_ERR_UNPACK_FAILED: return "解包失败";
        case BLE_AOC_ERR_CHECKSUM:      return "校验错误";
        case BLE_AOC_ERR_NO_DEVICE:     return "未找到蓝牙设备";
        case BLE_AOC_ERR_DISCOVERY:     return "服务发现失败";
        case BLE_AOC_ERR_BUFFER_FULL:   return "缓冲区已满";
        default:                        return "未知错误";
    }
}

const char* ble_aoc_msg_name(uint16_t msg_id)
{
    switch (msg_id) {
        case BLE_AOC_MSG_LOGIN:        return "机器人登录";
        case BLE_AOC_MSG_REALTIME:     return "实时信息上报";
        case BLE_AOC_MSG_CTRL_ACK:     return "控制器通用应答";
        case BLE_AOC_MSG_COMMAND:      return "后台下发命令";
        case BLE_AOC_MSG_PLATFORM_ACK: return "后台通用应答";
        default:                       return "未知消息";
    }
}

void ble_aoc_set_debug(int enable)
{
    g_debug_enabled = enable;
}

int ble_aoc_process_events(int timeout_ms)
{
    if (g_client_fd < 0) {
        return 0;
    }
    
    fd_set readfds;
    struct timeval tv;
    
    FD_ZERO(&readfds);
    FD_SET(g_client_fd, &readfds);
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    
    int sel_ret = select(g_client_fd + 1, &readfds, NULL, NULL, &tv);
    if (sel_ret <= 0) {
        return 0;
    }
    
    uint8_t buf[BLE_AOC_MAX_MTU];
    int len = read(g_client_fd, buf, sizeof(buf));
    
    if (len <= 0) {
        DEBUG_PRINT("连接已断开");
        g_connected = 0;
        g_client_fd = -1;
        if (g_connect_cb) {
            g_connect_cb(0, "");
        }
        return -1;
    }
    
    if (g_run_mode == BLE_AOC_MODE_SLAVE) {
        handle_att_pdu_slave(g_client_fd, buf, len);
    } else {
        handle_att_pdu_master(g_client_fd, buf, len);
    }
    
    return 1;
}
