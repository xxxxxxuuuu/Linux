#ifndef BLE_INTERNAL_H
#define BLE_INTERNAL_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <bluetooth/bluetooth.h>
#include <bluetooth/hci.h>
#include <bluetooth/hci_lib.h>
#include <bluetooth/l2cap.h>
#include <glib.h>
#include <pthread.h>

#include "ble_sdk.h"

// ATT Opcodes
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

// ATT Error Codes
#define ATT_ERR_INVALID_HANDLE    0x01
#define ATT_ERR_READ_NOT_PERM     0x02
#define ATT_ERR_WRITE_NOT_PERM    0x03
#define ATT_ERR_INVALID_PDU       0x04
#define ATT_ERR_ATTR_NOT_FOUND    0x0A
#define ATT_ERR_UNLIKELY          0x0E

// Handles
#define HANDLE_UART_SERVICE       0x0001
#define HANDLE_UART_CHAR_DECL     0x0002
#define HANDLE_UART_CHAR_VALUE    0x0003
#define HANDLE_UART_CCC           0x0004
#define HANDLE_MAX                0x0004
#define ATT_CID 4

struct ble_handle {
    ble_config_t config;
    ble_state_t state;
    pthread_mutex_t lock;
    
    // Socket FDs
    int server_fd;
    int client_fd;
    
    // GLib Loop
    GMainLoop *main_loop;
    guint server_watch_id;
    guint client_watch_id;
    
    // ATT State
    uint16_t mtu;
    uint16_t ccc_value;
    uint8_t uart_value[BLE_MAX_MTU];
    int uart_value_len;
    
    // Discovery State (Master Mode)
    uint16_t target_service_uuid;
    uint16_t target_char_uuid;
    uint16_t discovered_char_handle;
    uint16_t discovered_ccc_handle;
    uint16_t discovered_service_start;
    uint16_t discovered_service_end;
    int discovery_state;
    
    // Internal flags
    volatile sig_atomic_t stop_flag;
};

// Internal Functions
void ble_set_state(ble_handle_t *handle, ble_state_t new_state);
int send_att_response(int fd, uint8_t *data, int len);
void send_error_response(int fd, uint8_t opcode, uint16_t handle, uint8_t error);

#endif // BLE_INTERNAL_H
