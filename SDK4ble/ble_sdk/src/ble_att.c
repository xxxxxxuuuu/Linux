#include "ble_internal.h"

// Helper: Send ATT Response
int send_att_response(int fd, uint8_t *data, int len)
{
    return write(fd, data, len);
}

// Helper: Send Error Response
void send_error_response(int fd, uint8_t opcode, uint16_t handle, uint8_t error)
{
    uint8_t buf[5];
    buf[0] = ATT_OP_ERROR_RSP;
    buf[1] = opcode;
    buf[2] = handle & 0xFF;
    buf[3] = (handle >> 8) & 0xFF;
    buf[4] = error;
    send_att_response(fd, buf, 5);
}

// --- Slave Handlers ---

static void handle_mtu_request(ble_handle_t *handle, uint8_t *data, int len)
{
    if (len < 3) {
        send_error_response(handle->client_fd, ATT_OP_MTU_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }
    
    uint16_t client_mtu = data[1] | (data[2] << 8);
    handle->mtu = (client_mtu < BLE_MAX_MTU) ? client_mtu : BLE_MAX_MTU;
    
    uint8_t rsp[3];
    rsp[0] = ATT_OP_MTU_RSP;
    rsp[1] = handle->mtu & 0xFF;
    rsp[2] = (handle->mtu >> 8) & 0xFF;
    send_att_response(handle->client_fd, rsp, 3);
}

static void handle_read_by_group_type(ble_handle_t *handle, uint8_t *data, int len)
{
    if (len < 7) {
        send_error_response(handle->client_fd, ATT_OP_READ_BY_GROUP_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }
    
    uint16_t start_handle = data[1] | (data[2] << 8);
    uint16_t end_handle = data[3] | (data[4] << 8);
    uint16_t uuid = data[5] | (data[6] << 8);
    
    if (uuid != UUID_PRIMARY_SERVICE) {
        send_error_response(handle->client_fd, ATT_OP_READ_BY_GROUP_REQ, start_handle, ATT_ERR_ATTR_NOT_FOUND);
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
        
        uint16_t svc_uuid = handle->config.service_uuid ? handle->config.service_uuid : UUID_UART_SERVICE_DEFAULT;
        rsp[6] = svc_uuid & 0xFF;
        rsp[7] = (svc_uuid >> 8) & 0xFF;
        
        send_att_response(handle->client_fd, rsp, 8);
    } else {
        send_error_response(handle->client_fd, ATT_OP_READ_BY_GROUP_REQ, start_handle, ATT_ERR_ATTR_NOT_FOUND);
    }
}

static void handle_read_by_type(ble_handle_t *handle, uint8_t *data, int len)
{
    if (len < 7) {
        send_error_response(handle->client_fd, ATT_OP_READ_BY_TYPE_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }
    
    uint16_t start_handle = data[1] | (data[2] << 8);
    uint16_t end_handle = data[3] | (data[4] << 8);
    uint16_t uuid = data[5] | (data[6] << 8);
    
    if (uuid == UUID_CHARACTERISTIC) {
        if (start_handle <= HANDLE_UART_CHAR_DECL && end_handle >= HANDLE_UART_CHAR_DECL) {
            uint8_t rsp[9];
            rsp[0] = ATT_OP_READ_BY_TYPE_RSP;
            rsp[1] = 7;
            rsp[2] = HANDLE_UART_CHAR_DECL & 0xFF;
            rsp[3] = (HANDLE_UART_CHAR_DECL >> 8) & 0xFF;
            rsp[4] = 0x1E; // Properties: Write | WriteWithoutResponse | Notify
            rsp[5] = HANDLE_UART_CHAR_VALUE & 0xFF;
            rsp[6] = (HANDLE_UART_CHAR_VALUE >> 8) & 0xFF;
            
            uint16_t char_uuid = handle->config.char_uuid ? handle->config.char_uuid : UUID_UART_CHAR_DEFAULT;
            rsp[7] = char_uuid & 0xFF;
            rsp[8] = (char_uuid >> 8) & 0xFF;
            
            send_att_response(handle->client_fd, rsp, 9);
            return;
        }
    }
    
    send_error_response(handle->client_fd, ATT_OP_READ_BY_TYPE_REQ, start_handle, ATT_ERR_ATTR_NOT_FOUND);
}

static void handle_find_info(ble_handle_t *handle, uint8_t *data, int len)
{
    if (len < 5) {
        send_error_response(handle->client_fd, ATT_OP_FIND_INFO_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }
    
    uint16_t start_handle = data[1] | (data[2] << 8);
    uint16_t end_handle = data[3] | (data[4] << 8);
    
    uint8_t rsp[64];
    int pos = 0;
    rsp[pos++] = ATT_OP_FIND_INFO_RSP;
    rsp[pos++] = 0x01; // Format: Handle(2) + UUID(2)
    
    int found = 0;
    uint16_t char_uuid = handle->config.char_uuid ? handle->config.char_uuid : UUID_UART_CHAR_DEFAULT;

    for (uint16_t h = start_handle; h <= end_handle && h <= HANDLE_MAX; h++) {
        uint16_t uuid = 0;
        
        switch (h) {
            case HANDLE_UART_SERVICE: uuid = UUID_PRIMARY_SERVICE; break;
            case HANDLE_UART_CHAR_DECL: uuid = UUID_CHARACTERISTIC; break;
            case HANDLE_UART_CHAR_VALUE: uuid = char_uuid; break;
            case HANDLE_UART_CCC: uuid = UUID_CCC_DESC; break;
        }
        
        if (uuid != 0) {
            rsp[pos++] = h & 0xFF;
            rsp[pos++] = (h >> 8) & 0xFF;
            rsp[pos++] = uuid & 0xFF;
            rsp[pos++] = (uuid >> 8) & 0xFF;
            found = 1;
            break; // Found one, stop for simplicity
        }
    }
    
    if (!found) {
        send_error_response(handle->client_fd, ATT_OP_FIND_INFO_REQ, start_handle, ATT_ERR_ATTR_NOT_FOUND);
        return;
    }
    
    send_att_response(handle->client_fd, rsp, pos);
}

static void handle_read(ble_handle_t *handle, uint8_t *data, int len)
{
    if (len < 3) {
        send_error_response(handle->client_fd, ATT_OP_READ_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }
    
    uint16_t h = data[1] | (data[2] << 8);
    uint16_t svc_uuid = handle->config.service_uuid ? handle->config.service_uuid : UUID_UART_SERVICE_DEFAULT;
    uint16_t char_uuid = handle->config.char_uuid ? handle->config.char_uuid : UUID_UART_CHAR_DEFAULT;
    
    uint8_t rsp[256];
    int pos = 0;
    rsp[pos++] = ATT_OP_READ_RSP;
    
    switch (h) {
        case HANDLE_UART_SERVICE:
            rsp[pos++] = svc_uuid & 0xFF;
            rsp[pos++] = (svc_uuid >> 8) & 0xFF;
            break;
            
        case HANDLE_UART_CHAR_DECL:
            rsp[pos++] = 0x1E;
            rsp[pos++] = HANDLE_UART_CHAR_VALUE & 0xFF;
            rsp[pos++] = (HANDLE_UART_CHAR_VALUE >> 8) & 0xFF;
            rsp[pos++] = char_uuid & 0xFF;
            rsp[pos++] = (char_uuid >> 8) & 0xFF;
            break;
            
        case HANDLE_UART_CHAR_VALUE:
            if (handle->uart_value_len > 0) {
                memcpy(&rsp[pos], handle->uart_value, handle->uart_value_len);
                pos += handle->uart_value_len;
            }
            break;
            
        case HANDLE_UART_CCC:
            rsp[pos++] = handle->ccc_value & 0xFF;
            rsp[pos++] = (handle->ccc_value >> 8) & 0xFF;
            break;
            
        default:
            send_error_response(handle->client_fd, ATT_OP_READ_REQ, h, ATT_ERR_INVALID_HANDLE);
            return;
    }
    
    send_att_response(handle->client_fd, rsp, pos);
}

static void handle_write_slave(ble_handle_t *handle, uint8_t* data, int len, int need_response)
{
    if (len < 3) {
        if (need_response) 
            send_error_response(handle->client_fd, ATT_OP_WRITE_REQ, 0, ATT_ERR_INVALID_PDU);
        return;
    }

    uint16_t h = data[1] | (data[2] << 8);
    uint8_t* value = &data[3];
    int value_len = len - 3;

    switch (h) {
    case HANDLE_UART_CHAR_VALUE:
    {
        pthread_mutex_lock(&handle->lock);
        memcpy(handle->uart_value, value, value_len);
        handle->uart_value_len = value_len;
        pthread_mutex_unlock(&handle->lock);

        // Call User Callback
        if (handle->config.rx_cb) {
            handle->config.rx_cb(value, value_len, handle->config.user_data);
        }
        break;
    }

    case HANDLE_UART_CCC:
        if (value_len >= 2) {
            handle->ccc_value = value[0] | (value[1] << 8);
        }
        break;

    default:
        if (need_response) 
            send_error_response(handle->client_fd, ATT_OP_WRITE_REQ, h, ATT_ERR_INVALID_HANDLE);
        return;
    }

    if (need_response) {
        uint8_t rsp[1] = { ATT_OP_WRITE_RSP };
        send_att_response(handle->client_fd, rsp, 1);
    }
}

void handle_att_pdu_slave(ble_handle_t *handle, uint8_t *data, int len)
{
    if (len < 1) return;
    
    uint8_t opcode = data[0];
    
    switch (opcode) {
        case ATT_OP_MTU_REQ:
            handle_mtu_request(handle, data, len);
            break;
        case ATT_OP_READ_BY_GROUP_REQ:
            handle_read_by_group_type(handle, data, len);
            break;
        case ATT_OP_READ_BY_TYPE_REQ:
            handle_read_by_type(handle, data, len);
            break;
        case ATT_OP_FIND_INFO_REQ:
            handle_find_info(handle, data, len);
            break;
        case ATT_OP_READ_REQ:
            handle_read(handle, data, len);
            break;
        case ATT_OP_WRITE_REQ:
            handle_write_slave(handle, data, len, 1);
            break;
        case ATT_OP_WRITE_CMD:
            handle_write_slave(handle, data, len, 0);
            break;
        default:
            send_error_response(handle->client_fd, opcode, 0, ATT_ERR_UNLIKELY);
            break;
    }
}

// --- Master Handlers ---

// Forward declarations for master helpers (defined in ble_transfer.c mostly, but used here)
// Actually, state machine logic is better placed here if it reacts to ATT responses.

void master_discover_services(ble_handle_t *handle, uint16_t start_handle)
{
    uint8_t buf[7];
    buf[0] = ATT_OP_READ_BY_GROUP_REQ;
    buf[1] = start_handle & 0xFF;
    buf[2] = (start_handle >> 8) & 0xFF;
    buf[3] = 0xFF; buf[4] = 0xFF; 
    buf[5] = UUID_PRIMARY_SERVICE & 0xFF;
    buf[6] = (UUID_PRIMARY_SERVICE >> 8) & 0xFF;
    write(handle->client_fd, buf, 7);
}

void master_discover_characteristics(ble_handle_t *handle, uint16_t start, uint16_t end)
{
    uint8_t buf[7];
    buf[0] = ATT_OP_READ_BY_TYPE_REQ;
    buf[1] = start & 0xFF;
    buf[2] = (start >> 8) & 0xFF;
    buf[3] = end & 0xFF;
    buf[4] = (end >> 8) & 0xFF;
    buf[5] = UUID_CHARACTERISTIC & 0xFF;
    buf[6] = (UUID_CHARACTERISTIC >> 8) & 0xFF;
    write(handle->client_fd, buf, 7);
}

void master_find_info(ble_handle_t *handle, uint16_t start, uint16_t end)
{
    uint8_t buf[5];
    buf[0] = ATT_OP_FIND_INFO_REQ;
    buf[1] = start & 0xFF;
    buf[2] = (start >> 8) & 0xFF;
    buf[3] = end & 0xFF;
    buf[4] = (end >> 8) & 0xFF;
    write(handle->client_fd, buf, 5);
}

void master_subscribe_notifications(ble_handle_t *handle)
{
    if (handle->discovered_ccc_handle == 0) return;
    
    uint8_t buf[5];
    buf[0] = ATT_OP_WRITE_REQ;
    buf[1] = handle->discovered_ccc_handle & 0xFF;
    buf[2] = (handle->discovered_ccc_handle >> 8) & 0xFF;
    buf[3] = 0x01; 
    buf[4] = 0x00;
    write(handle->client_fd, buf, 5);
}

void handle_att_pdu_master(ble_handle_t *handle, uint8_t *data, int len)
{
    if (len < 1) return;
    uint8_t opcode = data[0];
    
    switch (opcode) {
        case ATT_OP_MTU_RSP:
            if (len >= 3) {
                handle->mtu = data[1] | (data[2] << 8);
                // Start Service Discovery
                handle->discovery_state = 1;
                handle->discovered_service_end = 0; // reusing this as last_service_end
                master_discover_services(handle, 0x0001);
            }
            break;
            
        case ATT_OP_MTU_REQ:
            if (len >= 3) {
                uint16_t slave_mtu = data[1] | (data[2] << 8);
                handle->mtu = (slave_mtu < BLE_MAX_MTU) ? slave_mtu : BLE_MAX_MTU;
                uint8_t rsp[3] = {ATT_OP_MTU_RSP, handle->mtu & 0xFF, (handle->mtu >> 8) & 0xFF};
                write(handle->client_fd, rsp, 3);
            }
            break;
            
        case ATT_OP_READ_BY_GROUP_RSP:
            if (len >= 4) {
                uint8_t record_len = data[1];
                int num_records = (len - 2) / record_len;
                int found_target = 0;
                uint16_t last_end = 0;
                
                for (int i = 0; i < num_records; i++) {
                    int offset = 2 + i * record_len;
                    uint16_t start = data[offset] | (data[offset + 1] << 8);
                    uint16_t end = data[offset + 2] | (data[offset + 3] << 8);
                    uint16_t uuid = data[offset + 4] | (data[offset + 5] << 8);
                    
                    last_end = end;
                    
                    if (uuid == handle->target_service_uuid) {
                        handle->discovered_service_start = start;
                        handle->discovered_service_end = end;
                        found_target = 1;
                    }
                }
                
                if (found_target) {
                    handle->discovery_state = 2;
                    master_discover_characteristics(handle, handle->discovered_service_start, handle->discovered_service_end);
                } else if (last_end < 0xFFFF) {
                    master_discover_services(handle, last_end + 1);
                } else {
                    // Not found, but maybe ready?
                    ble_set_state(handle, BLE_STATE_READY); 
                }
            }
            break;
            
        case ATT_OP_READ_BY_TYPE_RSP:
            if (len >= 9 && data[1] == 7) {
                // Simplified: assuming one char per response for now or just taking the first one
                uint16_t value_handle = data[5] | (data[6] << 8);
                uint16_t uuid = data[7] | (data[8] << 8);
                
                if (uuid == handle->target_char_uuid) {
                    handle->discovered_char_handle = value_handle;
                    handle->discovery_state = 3;
                    master_find_info(handle, value_handle + 1, value_handle + 1);
                }
            }
            break;
            
        case ATT_OP_FIND_INFO_RSP:
            if (len >= 6 && data[1] == 0x01) {
                uint16_t h = data[2] | (data[3] << 8);
                uint16_t uuid = data[4] | (data[5] << 8);
                
                if (uuid == UUID_CCC_DESC) {
                    handle->discovered_ccc_handle = h;
                    handle->discovery_state = 4;
                    master_subscribe_notifications(handle);
                }
            }
            break;
            
        case ATT_OP_WRITE_RSP:
            if (handle->discovery_state == 4) {
                handle->discovery_state = 5;
                ble_set_state(handle, BLE_STATE_READY);
            }
            break;
            
        case ATT_OP_HANDLE_NOTIFY:
            if (len >= 3) {
                int data_len = len - 3;
                if (handle->config.rx_cb) {
                    handle->config.rx_cb(&data[3], data_len, handle->config.user_data);
                }
            }
            break;
            
        case ATT_OP_ERROR_RSP:
             if (len >= 5) {
                 uint8_t error = data[4];
                 if (error == ATT_ERR_ATTR_NOT_FOUND) {
                     // If we fail to find CCC, we can still send data
                     if (handle->discovery_state == 3) {
                         handle->discovery_state = 5;
                         ble_set_state(handle, BLE_STATE_READY);
                     }
                 }
             }
             break;
    }
}
