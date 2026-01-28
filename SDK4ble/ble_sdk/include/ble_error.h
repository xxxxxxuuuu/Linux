#ifndef BLE_ERROR_H
#define BLE_ERROR_H

typedef enum {
    BLE_SUCCESS = 0,
    BLE_ERR_INVALID_PARAM = -1,
    BLE_ERR_OUT_OF_MEMORY = -2,
    BLE_ERR_TIMEOUT = -3,
    BLE_ERR_NOT_READY = -4,
    BLE_ERR_SEND_FAILED = -5,
    BLE_ERR_RECV_FAILED = -6,
    BLE_ERR_PROTOCOL = -7,
    BLE_ERR_INTERNAL = -8,
    BLE_ERR_ALREADY_EXISTS = -9,
    BLE_ERR_NOT_FOUND = -10,
    BLE_ERR_DISCONNECTED = -11
} ble_error_t;

const char *ble_strerror(ble_error_t err);

#endif // BLE_ERROR_H
