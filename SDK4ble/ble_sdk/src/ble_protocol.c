#include "ble_internal.h"
#include <time.h>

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

static int ascii_hex_to_binary(const char* input, int input_len, uint8_t* output, int output_max)
{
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

static uint8_t calculate_checksum(const uint8_t *data, int len)
{
    uint8_t checksum = 0;
    for (int i = 0; i < len; i++) {
        checksum ^= data[i];
    }
    return checksum;
}

static int protocol_unescape(const uint8_t *input, int input_len, uint8_t *output, int output_max)
{
    int out_pos = 0;
    int i = 0;
    
    while (i < input_len && out_pos < output_max) {
        if (input[i] == PROTOCOL_ESCAPE) {
            if (i + 1 >= input_len) {
                return -1;
            }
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
    for(int i=0; i<input_len; i++) {
        if (out_pos >= output_max - 1) return -1; 
        
        if (input[i] == PROTOCOL_FLAG) {
            if (out_pos + 2 > output_max) return -1;
            output[out_pos++] = PROTOCOL_ESCAPE;
            output[out_pos++] = PROTOCOL_ESCAPE_7E;
        } else if (input[i] == PROTOCOL_ESCAPE) {
            if (out_pos + 2 > output_max) return -1;
            output[out_pos++] = PROTOCOL_ESCAPE;
            output[out_pos++] = PROTOCOL_ESCAPE_7D;
        } else {
            output[out_pos++] = input[i];
        }
    }
    return out_pos;
}

int ble_proto_pack(uint16_t msg_id, const uint8_t *body, int body_len, 
                   uint16_t seq_num, char *out_buf, int out_size)
{
    uint8_t raw_buf[PROTOCOL_BUF_SIZE];
    uint8_t escaped_buf[PROTOCOL_BUF_SIZE];
    int pos = 0;
    
    // Header
    // Msg ID (2)
    raw_buf[pos++] = (msg_id >> 8) & 0xFF;
    raw_buf[pos++] = msg_id & 0xFF;
    
    // Body Len (2)
    raw_buf[pos++] = (body_len >> 8) & 0xFF;
    raw_buf[pos++] = body_len & 0xFF;
    
    // Timestamp (6)
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    raw_buf[pos++] = (t->tm_year + 1900) - 2000;
    raw_buf[pos++] = t->tm_mon + 1;
    raw_buf[pos++] = t->tm_mday;
    raw_buf[pos++] = t->tm_hour;
    raw_buf[pos++] = t->tm_min;
    raw_buf[pos++] = t->tm_sec;
    
    // Seq Num (2)
    raw_buf[pos++] = (seq_num >> 8) & 0xFF;
    raw_buf[pos++] = seq_num & 0xFF;
    
    // Body
    if (body && body_len > 0) {
        if (pos + body_len > PROTOCOL_BUF_SIZE) return -1;
        memcpy(raw_buf + pos, body, body_len);
        pos += body_len;
    }
    
    // Checksum
    uint8_t checksum = calculate_checksum(raw_buf, pos);
    raw_buf[pos++] = checksum;
    
    // Escape
    int escaped_len = protocol_escape(raw_buf, pos, escaped_buf, PROTOCOL_BUF_SIZE);
    if (escaped_len < 0) return -1;
    
    // Add Flags and Convert to Hex String
    if (out_size < (escaped_len + 2) * 2 + 1) return -1;
    
    char *ptr = out_buf;
    
    // Start Flag 7E
    ptr += sprintf(ptr, "%02X", PROTOCOL_FLAG);
    
    // Data
    for(int i=0; i<escaped_len; i++) {
        ptr += sprintf(ptr, "%02X", escaped_buf[i]);
    }
    
    // End Flag 7E
    ptr += sprintf(ptr, "%02X", PROTOCOL_FLAG);
    
    return (ptr - out_buf);
}

ble_error_t ble_proto_unpack(const char *hex_str, int str_len, ble_message_t *msg)
{
    if (!hex_str || !msg || str_len < 0) return BLE_ERR_INVALID_PARAM;
    
    // Convert Hex String to Binary
    uint8_t binary_buf[PROTOCOL_BUF_SIZE];
    int binary_len = ascii_hex_to_binary(hex_str, str_len, binary_buf, PROTOCOL_BUF_SIZE);
    
    if (binary_len < 2) return BLE_ERR_PROTOCOL;
    
    // Check Flags
    if (binary_buf[0] != PROTOCOL_FLAG || binary_buf[binary_len - 1] != PROTOCOL_FLAG) {
        return BLE_ERR_PROTOCOL;
    }
    
    // Unescape (excluding flags)
    uint8_t unescaped[PROTOCOL_BUF_SIZE];
    int unescaped_len = protocol_unescape(binary_buf + 1, binary_len - 2, unescaped, PROTOCOL_BUF_SIZE);
    
    if (unescaped_len < 13) { // Header(12) + Checksum(1)
        return BLE_ERR_PROTOCOL;
    }
    
    // Verify Checksum
    uint8_t recv_checksum = unescaped[unescaped_len - 1];
    uint8_t calc_checksum = calculate_checksum(unescaped, unescaped_len - 1);
    
    if (recv_checksum != calc_checksum) {
        return BLE_ERR_PROTOCOL;
    }
    
    // Parse Header
    msg->msg_id = (unescaped[0] << 8) | unescaped[1];
    int body_len = (unescaped[2] << 8) | unescaped[3];
    
    msg->timestamp.year = 2000 + unescaped[4];
    msg->timestamp.month = unescaped[5];
    msg->timestamp.day = unescaped[6];
    msg->timestamp.hour = unescaped[7];
    msg->timestamp.minute = unescaped[8];
    msg->timestamp.second = unescaped[9];
    
    msg->seq_num = (unescaped[10] << 8) | unescaped[11];
    msg->body_len = body_len;
    
    if (body_len > 0) {
        if (12 + body_len > unescaped_len - 1) return BLE_ERR_PROTOCOL; // Check length consistency
        
        msg->body = malloc(body_len);
        if (!msg->body) return BLE_ERR_OUT_OF_MEMORY;
        memcpy(msg->body, &unescaped[12], body_len);
    } else {
        msg->body = NULL;
    }
    
    return BLE_SUCCESS;
}

void ble_message_free(ble_message_t *msg) {
    if (msg && msg->body) {
        free(msg->body);
        msg->body = NULL;
    }
}
