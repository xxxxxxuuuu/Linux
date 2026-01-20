/*
 * BLE UART透传服务 for RK3399
 * Service UUID: FFE0
 * Characteristic UUID: FFE1
 * 
 * 编译: gcc -o ble_uart_server ble_uart_server.c -lbluetooth -lglib-2.0 -lgio-2.0 -lgobject-2.0 $(pkg-config --cflags glib-2.0 gio-2.0)
 * 运行: sudo ./ble_uart_server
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
#include <gio/gio.h>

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
#define UUID_GAP_SERVICE          0x1800
#define UUID_GATT_SERVICE         0x1801
#define UUID_PRIMARY_SERVICE      0x2800
#define UUID_CHARACTERISTIC       0x2803
#define UUID_CCC_DESC             0x2902
#define UUID_DEVICE_NAME          0x2A00
#define UUID_APPEARANCE           0x2A01

/* 自定义UART服务UUID */
#define UUID_UART_SERVICE         0xFFE0
#define UUID_UART_CHAR            0xFFE1

/* 属性句柄定义 */
#define HANDLE_GAP_SERVICE        0x0001
#define HANDLE_GAP_DEVICE_NAME    0x0002
#define HANDLE_GAP_DEVICE_NAME_V  0x0003
#define HANDLE_GAP_APPEARANCE     0x0004
#define HANDLE_GAP_APPEARANCE_V   0x0005

#define HANDLE_GATT_SERVICE       0x0010

#define HANDLE_UART_SERVICE       0x0020
#define HANDLE_UART_CHAR          0x0021
#define HANDLE_UART_CHAR_VALUE    0x0022
#define HANDLE_UART_CCC           0x0023

#define MAX_MTU 512

/* 全局变量 */
static int server_fd = -1;
static int client_fd = -1;
static GMainLoop *main_loop = NULL;
static GIOChannel *client_channel = NULL;
static uint16_t mtu = 23;
static uint16_t ccc_value = 0;  /* Client Characteristic Configuration */
static uint8_t uart_value[MAX_MTU];
static int uart_value_len = 0;
static const char *device_name = "RK3399-UART";

/* 函数声明 */
static void send_notification(const uint8_t *data, int len);

/* 发送ATT响应 */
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
}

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
    
    if (uuid != UUID_PRIMARY_SERVICE) {
        send_error_response(fd, ATT_OP_READ_BY_GROUP_REQ, start_handle, ATT_ERR_ATTR_NOT_FOUND);
        return;
    }
    
    uint8_t rsp[256];
    int pos = 0;
    rsp[pos++] = ATT_OP_READ_BY_GROUP_RSP;
    rsp[pos++] = 6;  /* 每条记录长度: 2+2+2 */
    
    int found = 0;
    
    /* GAP Service */
    if (start_handle <= HANDLE_GAP_SERVICE && end_handle >= HANDLE_GAP_SERVICE) {
        rsp[pos++] = HANDLE_GAP_SERVICE & 0xFF;
        rsp[pos++] = (HANDLE_GAP_SERVICE >> 8) & 0xFF;
        rsp[pos++] = HANDLE_GAP_APPEARANCE_V & 0xFF;
        rsp[pos++] = (HANDLE_GAP_APPEARANCE_V >> 8) & 0xFF;
        rsp[pos++] = UUID_GAP_SERVICE & 0xFF;
        rsp[pos++] = (UUID_GAP_SERVICE >> 8) & 0xFF;
        found = 1;
    }
    
    /* GATT Service */
    if (start_handle <= HANDLE_GATT_SERVICE && end_handle >= HANDLE_GATT_SERVICE && !found) {
        rsp[pos++] = HANDLE_GATT_SERVICE & 0xFF;
        rsp[pos++] = (HANDLE_GATT_SERVICE >> 8) & 0xFF;
        rsp[pos++] = HANDLE_GATT_SERVICE & 0xFF;
        rsp[pos++] = (HANDLE_GATT_SERVICE >> 8) & 0xFF;
        rsp[pos++] = UUID_GATT_SERVICE & 0xFF;
        rsp[pos++] = (UUID_GATT_SERVICE >> 8) & 0xFF;
        found = 1;
    }
    
    /* UART Service */
    if (start_handle <= HANDLE_UART_SERVICE && end_handle >= HANDLE_UART_SERVICE && !found) {
        rsp[pos++] = HANDLE_UART_SERVICE & 0xFF;
        rsp[pos++] = (HANDLE_UART_SERVICE >> 8) & 0xFF;
        rsp[pos++] = HANDLE_UART_CCC & 0xFF;
        rsp[pos++] = (HANDLE_UART_CCC >> 8) & 0xFF;
        rsp[pos++] = UUID_UART_SERVICE & 0xFF;
        rsp[pos++] = (UUID_UART_SERVICE >> 8) & 0xFF;
        found = 1;
    }
    
    if (!found) {
        send_error_response(fd, ATT_OP_READ_BY_GROUP_REQ, start_handle, ATT_ERR_ATTR_NOT_FOUND);
        return;
    }
    
    send_att_response(fd, rsp, pos);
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
    
    uint8_t rsp[256];
    int pos = 0;
    int found = 0;
    
    if (uuid == UUID_CHARACTERISTIC) {
        /* 查找特征值声明 */
        rsp[pos++] = ATT_OP_READ_BY_TYPE_RSP;
        rsp[pos++] = 7;  /* 每条记录长度 */
        
        /* GAP Device Name */
        if (start_handle <= HANDLE_GAP_DEVICE_NAME && end_handle >= HANDLE_GAP_DEVICE_NAME) {
            rsp[pos++] = HANDLE_GAP_DEVICE_NAME & 0xFF;
            rsp[pos++] = (HANDLE_GAP_DEVICE_NAME >> 8) & 0xFF;
            rsp[pos++] = 0x02;  /* properties: read */
            rsp[pos++] = HANDLE_GAP_DEVICE_NAME_V & 0xFF;
            rsp[pos++] = (HANDLE_GAP_DEVICE_NAME_V >> 8) & 0xFF;
            rsp[pos++] = UUID_DEVICE_NAME & 0xFF;
            rsp[pos++] = (UUID_DEVICE_NAME >> 8) & 0xFF;
            found = 1;
        }
        /* GAP Appearance */
        else if (start_handle <= HANDLE_GAP_APPEARANCE && end_handle >= HANDLE_GAP_APPEARANCE) {
            rsp[pos++] = HANDLE_GAP_APPEARANCE & 0xFF;
            rsp[pos++] = (HANDLE_GAP_APPEARANCE >> 8) & 0xFF;
            rsp[pos++] = 0x02;  /* properties: read */
            rsp[pos++] = HANDLE_GAP_APPEARANCE_V & 0xFF;
            rsp[pos++] = (HANDLE_GAP_APPEARANCE_V >> 8) & 0xFF;
            rsp[pos++] = UUID_APPEARANCE & 0xFF;
            rsp[pos++] = (UUID_APPEARANCE >> 8) & 0xFF;
            found = 1;
        }
        /* UART Characteristic */
        else if (start_handle <= HANDLE_UART_CHAR && end_handle >= HANDLE_UART_CHAR) {
            rsp[pos++] = HANDLE_UART_CHAR & 0xFF;
            rsp[pos++] = (HANDLE_UART_CHAR >> 8) & 0xFF;
            rsp[pos++] = 0x1E;  /* properties: read, write, write no rsp, notify */
            rsp[pos++] = HANDLE_UART_CHAR_VALUE & 0xFF;
            rsp[pos++] = (HANDLE_UART_CHAR_VALUE >> 8) & 0xFF;
            rsp[pos++] = UUID_UART_CHAR & 0xFF;
            rsp[pos++] = (UUID_UART_CHAR >> 8) & 0xFF;
            found = 1;
        }
    }
    else if (uuid == UUID_DEVICE_NAME) {
        /* 读取设备名称 */
        rsp[pos++] = ATT_OP_READ_BY_TYPE_RSP;
        int name_len = strlen(device_name);
        rsp[pos++] = 2 + name_len;
        rsp[pos++] = HANDLE_GAP_DEVICE_NAME_V & 0xFF;
        rsp[pos++] = (HANDLE_GAP_DEVICE_NAME_V >> 8) & 0xFF;
        memcpy(&rsp[pos], device_name, name_len);
        pos += name_len;
        found = 1;
    }
    
    if (!found) {
        send_error_response(fd, ATT_OP_READ_BY_TYPE_REQ, start_handle, ATT_ERR_ATTR_NOT_FOUND);
        return;
    }
    
    send_att_response(fd, rsp, pos);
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
    
    uint8_t rsp[256];
    int pos = 0;
    rsp[pos++] = ATT_OP_FIND_INFO_RSP;
    rsp[pos++] = 0x01;  /* format: 16-bit UUIDs */
    
    int found = 0;
    
    /* UART CCC Descriptor */
    if (start_handle <= HANDLE_UART_CCC && end_handle >= HANDLE_UART_CCC) {
        rsp[pos++] = HANDLE_UART_CCC & 0xFF;
        rsp[pos++] = (HANDLE_UART_CCC >> 8) & 0xFF;
        rsp[pos++] = UUID_CCC_DESC & 0xFF;
        rsp[pos++] = (UUID_CCC_DESC >> 8) & 0xFF;
        found = 1;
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
    uint8_t rsp[256];
    int pos = 0;
    
    rsp[pos++] = ATT_OP_READ_RSP;
    
    switch (handle) {
        case HANDLE_GAP_DEVICE_NAME_V:
            memcpy(&rsp[pos], device_name, strlen(device_name));
            pos += strlen(device_name);
            break;
            
        case HANDLE_GAP_APPEARANCE_V:
            rsp[pos++] = 0x00;
            rsp[pos++] = 0x00;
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

/* 处理Write请求 */
static void handle_write(int fd, uint8_t *data, int len, int need_response)
{
    printf("[DEBUG] Write请求: len=%d, handle=0x%04X\n", len, (len >= 3) ? (data[1] | (data[2] << 8)) : 0);
    if (len < 3) {
        if (need_response)
            send_error_response(fd, ATT_OP_WRITE_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }
    
    uint16_t handle = data[1] | (data[2] << 8);
    uint8_t *value = &data[3];
    int value_len = len - 3;
    
    switch (handle) {
        case HANDLE_UART_CHAR_VALUE:
            /* 收到主机写入的数据 */
            memcpy(uart_value, value, value_len);
            uart_value_len = value_len;
            uart_value[value_len] = '\0';
            printf("[接收] 主机发来: %s\n", uart_value);
            break;
            
        case HANDLE_UART_CCC:
            /* 主机配置通知 */
            if (value_len >= 2) {
                ccc_value = value[0] | (value[1] << 8);
                if (ccc_value & 0x01) {
                    printf("[通知] 主机已订阅通知\n");
                } else {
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

/* 发送通知给主机 */
static void send_notification(const uint8_t *data, int len)
{
    if (client_fd < 0 || !(ccc_value & 0x01)) {
        printf("[错误] 无法发送：未连接或未订阅通知\n");
        return;
    }
    //构造消息包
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

/* 处理ATT数据包 */
static void handle_att_pdu(int fd, uint8_t *data, int len)
{
    if (len < 1) return;
    uint8_t opcode = data[0];

    // 添加这行调试
    printf("[DEBUG] 收到ATT包: opcode=0x%02X, len=%d\n", opcode, len);
    uint8_t opcode = data[0];
    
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
            handle_write(fd, data, len, 1);
            break;
            
        case ATT_OP_WRITE_CMD:
            handle_write(fd, data, len, 0);
            break;
            
        default:
            printf("[警告] 未知ATT操作码: 0x%02X\n", opcode);
            send_error_response(fd, opcode, 0, ATT_ERR_UNLIKELY);
            break;
    }
}

/* 客户端数据回调 */
static gboolean client_data_callback(GIOChannel *channel, GIOCondition condition, gpointer user_data)
{
    if (condition & (G_IO_HUP | G_IO_ERR | G_IO_NVAL)) {
        printf("[断开] 主机已断开连接\n");
        client_fd = -1;
        ccc_value = 0;
        return FALSE;
    }
    
    uint8_t buf[MAX_MTU];
    int len = read(client_fd, buf, sizeof(buf));
    
    if (len <= 0) {
        printf("[断开] 主机已断开连接\n");
        client_fd = -1;
        ccc_value = 0;
        return FALSE;
    }
    
    handle_att_pdu(client_fd, buf, len);
    return TRUE;
}

/* 服务器连接回调 */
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
    
    /* 重置状态 */
    mtu = 23;
    ccc_value = 0;
    
    client_channel = g_io_channel_unix_new(client_fd);
    g_io_add_watch(client_channel, G_IO_IN | G_IO_HUP | G_IO_ERR | G_IO_NVAL,
                   client_data_callback, NULL);
    
    return TRUE;
}

/* 标准输入回调 - 处理用户输入 */
static gboolean stdin_callback(GIOChannel *channel, GIOCondition condition, gpointer user_data)
{
    char buf[256];
    
    if (fgets(buf, sizeof(buf), stdin) == NULL) {
        return TRUE;
    }
    
    /* 去掉换行符 */
    int len = strlen(buf);
    if (len > 0 && buf[len-1] == '\n') {
        buf[len-1] = '\0';
        len--;
    }
    
    if (len > 0) {
        send_notification((uint8_t *)buf, len);
    }
    
    return TRUE;
}

/* 设置广播参数 */
static int setup_advertising(int dev_id)
{
    int dd = hci_open_dev(dev_id);
    if (dd < 0) {
        perror("hci_open_dev");
        return -1;
    }
    
    /* 停止广播 */
    hci_le_set_advertise_enable(dd, 0, 1000);
    
    /* 设置广播参数 */
    struct hci_request rq;
    le_set_advertising_parameters_cp adv_params;
    uint8_t status;
    
    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.min_interval = htobs(0x0020);  /* 20ms */
    adv_params.max_interval = htobs(0x0040);  /* 40ms */
    adv_params.advtype = 0x00;  /* ADV_IND: 可连接的非定向广播 */
    adv_params.own_bdaddr_type = 0x00;  /* public address */
    adv_params.chan_map = 0x07;  /* 所有通道 */
    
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
    
    /* 设置广播数据 */
    uint8_t adv_data[32];
    int pos = 0;
    
    /* Flags */
    adv_data[pos++] = 2;
    adv_data[pos++] = 0x01;
    adv_data[pos++] = 0x06;  /* LE General Discoverable, BR/EDR Not Supported */
    
    /* Complete Local Name */
    int name_len = strlen(device_name);
    adv_data[pos++] = name_len + 1;
    adv_data[pos++] = 0x09;
    memcpy(&adv_data[pos], device_name, name_len);
    pos += name_len;
    
    /* 16-bit Service UUID */
    adv_data[pos++] = 3;
    adv_data[pos++] = 0x03;
    adv_data[pos++] = UUID_UART_SERVICE & 0xFF;
    adv_data[pos++] = (UUID_UART_SERVICE >> 8) & 0xFF;
    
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
    
    /* 开启广播 */
    if (hci_le_set_advertise_enable(dd, 1, 1000) < 0) {
        perror("开启广播失败");
        hci_close_dev(dd);
        return -1;
    }
    
    printf("[广播] BLE广播已开启\n");
    hci_close_dev(dd);
    return 0;
}

/* 信号处理 */
static void signal_handler(int sig)
{
    printf("\n正在停止服务...\n");
    if (main_loop)
        g_main_loop_quit(main_loop);
}

int main(int argc, char *argv[])
{
    int dev_id;
    struct sockaddr_l2 addr;//专属于蓝牙模块的结构体，can用的是sockaddr——can
    
    printf("========================================\n");
    printf("RK3399 BLE UART透传服务\n");
    printf("Service UUID: FFE0\n");
    printf("Characteristic UUID: FFE1\n");
    printf("========================================\n");
    
    /* 获取蓝牙设备 */
    dev_id = hci_get_route(NULL);//特定用法自动寻找蓝牙，得到hci0，dev——id=0
    if (dev_id < 0) {
        perror("找不到蓝牙设备");
        return 1;
    }
    
    printf("[初始化] 使用蓝牙设备: hci%d\n", dev_id);
    
    /* 设置广播 */
    if (setup_advertising(dev_id) < 0) {
        return 1;
    }
    
    /* socket套路，serve_fd其实就是一个int的数字，但是socket他实际上往内核了注册了一个进程表，里面有这个socket对象的一部分内容，但是没有
    地址等重要信息，bind为什么需要一个结构体，就是要把地址等东西塞进去，所以之后我去使用write等，直接写5其实就可以了，应为类似的代码
    就是在系统内核里去索引*/
    server_fd = socket(PF_BLUETOOTH, SOCK_SEQPACKET, BTPROTO_L2CAP);
    if (server_fd < 0) {
        perror("socket");
        return 1;
    }
    memset(&addr, 0, sizeof(addr));//为了确保没错加的全变成0
    addr.l2_family = AF_BLUETOOTH;
    addr.l2_cid = htobs(ATT_CID);
    addr.l2_bdaddr_type = BDADDR_LE_PUBLIC;
    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(server_fd);
        return 1;
    }
    
    /* 监听连接，修改内核添加等待，内核开始监听蓝牙请求 */
    if (listen(server_fd, 1) < 0) {
        perror("listen");
        close(server_fd);
        return 1;
    }
    
    printf("[监听] 等待主机连接...\n");
    printf("输入文字并回车可发送数据给主机\n");
    printf("========================================\n");
    
    /* 设置信号处理 */
    signal(SIGINT, signal_handler);//sigint当我输入ctrl+c的时候调用signal_handler函数退出循环
    signal(SIGTERM, signal_handler);//sigterm是kill指令
    
    /* 创建主循环 */
    main_loop = g_main_loop_new(NULL, FALSE);//null相当于自己分配优先级，false不用直接开始   
    /* ====================================================== */
    /* 添加服务器监听 */
    GIOChannel *server_channel = g_io_channel_unix_new(server_fd);//把fd包装成GIOChannel对象用于g_io_add_watch函数使用，相对于强制类型转换
    g_io_add_watch(server_channel, G_IO_IN, server_accept_callback, NULL);//所以就在监听强制转换后的server进程G_IO_IN就相当于有事件
    
    /* 添加标准输入监听 */
    GIOChannel *stdin_channel = g_io_channel_unix_new(STDIN_FILENO);//监听键盘输入
    g_io_add_watch(stdin_channel, G_IO_IN, stdin_callback, NULL);
    /* ====================================================== */
    /* 运行主循环 */
    g_main_loop_run(main_loop);//配套主循环使用，所以中间的就是整个循环要做的事情
    
    /* 清理 */
    if (client_fd >= 0)
        close(client_fd);
    close(server_fd);
    g_main_loop_unref(main_loop);
    
    printf("服务已停止\n");
    return 0;
}
