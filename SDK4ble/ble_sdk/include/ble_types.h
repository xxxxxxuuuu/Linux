#ifndef BLE_TYPES_H
#define BLE_TYPES_H

#include <stdint.h>
#include "ble_error.h"

// Forward declaration of the handle
typedef struct ble_handle ble_handle_t;

// BLE States
typedef enum {
    BLE_STATE_IDLE = 0,
    BLE_STATE_ADVERTISING,
    BLE_STATE_CONNECTING,
    BLE_STATE_CONNECTED,
    BLE_STATE_READY,
    BLE_STATE_ERROR
} ble_state_t;

// BLE Run Mode
typedef enum {
    BLE_MODE_SLAVE = 0,
    BLE_MODE_MASTER = 1
} ble_run_mode_t;

// Callbacks
typedef void (*ble_receive_cb)(const uint8_t *data, int len, void *user_data);
typedef void (*ble_state_cb)(ble_state_t old_state, ble_state_t new_state, void *user_data);

// Configuration Structure
typedef struct {
    ble_run_mode_t mode;
    const char *device_name;
    const char *target_mac; // For Master mode
    int mtu;
    
    // Callbacks
    ble_receive_cb rx_cb;
    ble_state_cb state_cb;
    void *user_data;
    
    // UUID configuration (optional, can use defaults if 0)
    uint16_t service_uuid;
    uint16_t char_uuid;
} ble_config_t;

// Protocol Message Structure
typedef struct {
    uint16_t msg_id;
    uint8_t *body;
    int body_len;
    uint16_t seq_num;
    struct {
        int year;
        int month;
        int day;
        int hour;
        int minute;
        int second;
    } timestamp;
} ble_message_t;

#endif // BLE_TYPES_H
