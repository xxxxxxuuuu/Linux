#ifndef BLE_SDK_H
#define BLE_SDK_H

#ifdef __cplusplus
extern "C" {
#endif

#include "ble_types.h"
#include "ble_error.h"
#include "ble_config.h"

// 1. Connection Management
ble_error_t ble_create(const ble_config_t *config, ble_handle_t **handle);
ble_error_t ble_start(ble_handle_t *handle);
ble_state_t ble_get_state(ble_handle_t *handle);
int ble_is_ready(ble_handle_t *handle);
void ble_destroy(ble_handle_t *handle);

// 2. Data Transfer
int ble_send(ble_handle_t *handle, const uint8_t *data, int len);
int ble_send_hex(ble_handle_t *handle, const char *hex_str);
int ble_receive(ble_handle_t *handle, uint8_t *buf, int buf_size, int timeout_ms);
void ble_run_loop(ble_handle_t *handle);
void ble_stop_loop(ble_handle_t *handle);

// 3. Protocol Processing
int ble_proto_pack(uint16_t msg_id, const uint8_t *body, int body_len, 
                   uint16_t seq_num, char *out_buf, int out_size);
ble_error_t ble_proto_unpack(const char *hex_str, int str_len, ble_message_t *msg);
void ble_message_free(ble_message_t *msg); // Helper to free body if needed

// Error Helper
const char *ble_strerror(ble_error_t err);

#ifdef __cplusplus
}
#endif

#endif // BLE_SDK_H
