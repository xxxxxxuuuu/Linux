#include "ble_internal.h"

int ble_send(ble_handle_t *handle, const uint8_t *data, int len)
{
    if (!handle || !data || len <= 0) return BLE_ERR_INVALID_PARAM;
    if (handle->client_fd < 0) return BLE_ERR_DISCONNECTED;
    
    // Check if ready (especially for Master)
    if (handle->config.mode == BLE_MODE_MASTER) {
        if (handle->state != BLE_STATE_READY) return BLE_ERR_NOT_READY;
        if (handle->discovered_char_handle == 0) return BLE_ERR_NOT_READY;
        
        uint8_t buf[BLE_MAX_MTU];
        buf[0] = ATT_OP_WRITE_CMD;
        buf[1] = handle->discovered_char_handle & 0xFF;
        buf[2] = (handle->discovered_char_handle >> 8) & 0xFF;
        
        int max_payload = handle->mtu - 3;
        int copy_len = (len < max_payload) ? len : max_payload;
        
        memcpy(&buf[3], data, copy_len);
        
        if (write(handle->client_fd, buf, 3 + copy_len) < 0) {
            return BLE_ERR_SEND_FAILED;
        }
        return copy_len;
    } else {
        // Slave Mode: Send Notification
        // Check CCC
        if (!(handle->ccc_value & 0x01)) return BLE_ERR_NOT_READY;
        
        uint8_t buf[BLE_MAX_MTU];
        buf[0] = ATT_OP_HANDLE_NOTIFY;
        buf[1] = HANDLE_UART_CHAR_VALUE & 0xFF;
        buf[2] = (HANDLE_UART_CHAR_VALUE >> 8) & 0xFF;
        
        int max_payload = handle->mtu - 3;
        int copy_len = (len < max_payload) ? len : max_payload;
        
        memcpy(&buf[3], data, copy_len);
        
        if (write(handle->client_fd, buf, 3 + copy_len) < 0) {
            return BLE_ERR_SEND_FAILED;
        }
        return copy_len;
    }
}

int ble_send_hex(ble_handle_t *handle, const char *hex_str)
{
    // Simplified: Just pass through to ble_send if user handles conversion
    // Or if this is meant to convert hex string to binary then send:
    // For now, assuming direct send of text or binary depends on usage.
    // Based on req: "int ble_send_hex(..., const char *hex_str)"
    // It implies converting hex string to bytes and sending.
    
    // Reuse the conversion logic from ble_protocol.c if exposed, or duplicate small part
    // Since ble_protocol.c has static helper, let's just do a simple one here or expose it.
    // For safety, let's implement a quick converter here.
    
    int len = strlen(hex_str);
    if (len % 2 != 0) return BLE_ERR_INVALID_PARAM;
    
    int bin_len = len / 2;
    uint8_t *buf = malloc(bin_len);
    if (!buf) return BLE_ERR_OUT_OF_MEMORY;
    
    for (int i = 0; i < bin_len; i++) {
        unsigned int val;
        sscanf(&hex_str[i*2], "%02x", &val);
        buf[i] = (uint8_t)val;
    }
    
    int ret = ble_send(handle, buf, bin_len);
    free(buf);
    return ret;
}

int ble_receive(ble_handle_t *handle, uint8_t *buf, int buf_size, int timeout_ms)
{
    // Synchronous receive is tricky with GLib loop.
    // Ideally users use the callback. 
    // If they strictly need sync receive, we might need to peek or wait on condition.
    // But since we are running a GMainLoop in ble_run_loop, this function might be blocking 
    // if called from another thread, or if not using run_loop.
    
    // For this SDK, we encourage Callback mode.
    // If we MUST support sync receive, we would need a queue.
    return BLE_ERR_INTERNAL; // Not fully supported in Async/Callback architecture yet
}

const char *ble_strerror(ble_error_t err)
{
    switch (err) {
        case BLE_SUCCESS: return "Success";
        case BLE_ERR_INVALID_PARAM: return "Invalid Parameter";
        case BLE_ERR_OUT_OF_MEMORY: return "Out of Memory";
        case BLE_ERR_TIMEOUT: return "Timeout";
        case BLE_ERR_NOT_READY: return "Not Ready";
        case BLE_ERR_SEND_FAILED: return "Send Failed";
        case BLE_ERR_RECV_FAILED: return "Receive Failed";
        case BLE_ERR_PROTOCOL: return "Protocol Error";
        case BLE_ERR_INTERNAL: return "Internal Error";
        case BLE_ERR_ALREADY_EXISTS: return "Already Exists";
        case BLE_ERR_NOT_FOUND: return "Not Found";
        case BLE_ERR_DISCONNECTED: return "Disconnected";
        default: return "Unknown Error";
    }
}
