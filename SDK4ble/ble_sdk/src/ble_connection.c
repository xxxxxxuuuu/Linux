#include "ble_internal.h"

// Helper: Set State with Callback
void ble_set_state(ble_handle_t *handle, ble_state_t new_state)
{
    if (!handle) return;
    
    pthread_mutex_lock(&handle->lock);
    ble_state_t old_state = handle->state;
    handle->state = new_state;
    pthread_mutex_unlock(&handle->lock);
    
    if (old_state != new_state && handle->config.state_cb) {
        handle->config.state_cb(old_state, new_state, handle->config.user_data);
    }
}

// Forward Declarations
void handle_att_pdu_slave(ble_handle_t *handle, uint8_t *data, int len);
void handle_att_pdu_master(ble_handle_t *handle, uint8_t *data, int len);

static gboolean client_data_callback(GIOChannel *channel, GIOCondition condition, gpointer user_data)
{
    ble_handle_t *handle = (ble_handle_t *)user_data;
    
    if (condition & (G_IO_HUP | G_IO_ERR | G_IO_NVAL)) {
        printf("[SDK] Client socket HUP/ERR/NVAL\n");
        ble_set_state(handle, BLE_STATE_ERROR);
        handle->client_fd = -1;
        handle->client_watch_id = 0; // Invalidated
        return FALSE; // Remove source
    }
    
    uint8_t buf[BLE_MAX_MTU];
    int len = read(handle->client_fd, buf, sizeof(buf));
    
    if (len < 0) {
        if (errno == EAGAIN || errno == EINTR) {
            return TRUE; // Continue watching
        }
        printf("[SDK] Read failed: %s\n", strerror(errno));
        ble_set_state(handle, BLE_STATE_ERROR);
        handle->client_fd = -1;
        handle->client_watch_id = 0;
        return FALSE;
    } else if (len == 0) {
        printf("[SDK] Client disconnected (EOF)\n");
        ble_set_state(handle, BLE_STATE_ERROR);
        handle->client_fd = -1;
        handle->client_watch_id = 0;
        return FALSE;
    }
    
    if (handle->config.mode == BLE_MODE_SLAVE) {
        handle_att_pdu_slave(handle, buf, len);
    } else {
        handle_att_pdu_master(handle, buf, len);
    }
    
    return TRUE;
}

static gboolean server_accept_callback(GIOChannel *channel, GIOCondition condition, gpointer user_data)
{
    ble_handle_t *handle = (ble_handle_t *)user_data;
    struct sockaddr_l2 addr;
    socklen_t addrlen = sizeof(addr);
    
    int client = accept(handle->server_fd, (struct sockaddr *)&addr, &addrlen);
    if (client < 0) {
        return TRUE;
    }
    
    // If we already have a client, close it? For now, we overwrite.
    if (handle->client_fd >= 0) {
        close(handle->client_fd);
        if (handle->client_watch_id > 0) {
            g_source_remove(handle->client_watch_id);
        }
    }
    
    handle->client_fd = client;
    handle->mtu = BLE_DEFAULT_MTU;
    handle->ccc_value = 0;
    
    ble_set_state(handle, BLE_STATE_CONNECTED);
    
    GIOChannel *client_channel = g_io_channel_unix_new(client);
    handle->client_watch_id = g_io_add_watch(client_channel, G_IO_IN | G_IO_HUP | G_IO_ERR | G_IO_NVAL, 
                   client_data_callback, handle);
    g_io_channel_unref(client_channel); // Unref, watch holds reference
                   
    return TRUE;
}

ble_error_t ble_create(const ble_config_t *config, ble_handle_t **handle)
{
    if (!config || !handle) return BLE_ERR_INVALID_PARAM;
    
    ble_handle_t *h = calloc(1, sizeof(ble_handle_t));
    if (!h) return BLE_ERR_OUT_OF_MEMORY;
    
    memcpy(&h->config, config, sizeof(ble_config_t));
    h->state = BLE_STATE_IDLE;
    h->server_fd = -1;
    h->client_fd = -1;
    h->mtu = BLE_DEFAULT_MTU;
    
    // Set UUID defaults if not provided
    if (h->config.service_uuid == 0) h->config.service_uuid = UUID_UART_SERVICE_DEFAULT;
    if (h->config.char_uuid == 0) h->config.char_uuid = UUID_UART_CHAR_DEFAULT;
    
    if (h->config.mode == BLE_MODE_MASTER) {
        h->target_service_uuid = h->config.service_uuid;
        h->target_char_uuid = h->config.char_uuid;
    }

    pthread_mutex_init(&h->lock, NULL);
    h->main_loop = g_main_loop_new(NULL, FALSE);
    
    *handle = h;
    return BLE_SUCCESS;
}

static int setup_advertising(ble_handle_t *handle)
{
    int dev_id = hci_get_route(NULL);
    int dd = hci_open_dev(dev_id);
    if (dd < 0) return -1;
    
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
        return -1;
    }
    
    uint8_t adv_data[32];
    int pos = 0;
    
    adv_data[pos++] = 2;
    adv_data[pos++] = 0x01;
    adv_data[pos++] = 0x06;
    
    int name_len = strlen(handle->config.device_name);
    if (name_len > 20) name_len = 20; // Limit name length
    
    adv_data[pos++] = name_len + 1;
    adv_data[pos++] = 0x09;
    memcpy(&adv_data[pos], handle->config.device_name, name_len);
    pos += name_len;
    
    // Add Service UUID to Adv Data
    adv_data[pos++] = 3;
    adv_data[pos++] = 0x03;
    adv_data[pos++] = handle->config.service_uuid & 0xFF;
    adv_data[pos++] = (handle->config.service_uuid >> 8) & 0xFF;
    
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
    
    hci_send_req(dd, &rq, 1000);
    
    hci_le_set_advertise_enable(dd, 1, 1000);
    hci_close_dev(dd);
    return 0;
}

static int start_slave(ble_handle_t *handle)
{
    if (setup_advertising(handle) < 0) return BLE_ERR_INTERNAL;
    
    handle->server_fd = socket(PF_BLUETOOTH, SOCK_SEQPACKET, BTPROTO_L2CAP);
    if (handle->server_fd < 0) return BLE_ERR_INTERNAL;
    
    struct sockaddr_l2 loc_addr;
    memset(&loc_addr, 0, sizeof(loc_addr));
    loc_addr.l2_family = AF_BLUETOOTH;
    loc_addr.l2_cid = htobs(ATT_CID);
    loc_addr.l2_bdaddr_type = BDADDR_LE_PUBLIC;
    
    if (bind(handle->server_fd, (struct sockaddr *)&loc_addr, sizeof(loc_addr)) < 0) {
        close(handle->server_fd);
        return BLE_ERR_INTERNAL;
    }
    
    if (listen(handle->server_fd, 1) < 0) {
        close(handle->server_fd);
        return BLE_ERR_INTERNAL;
    }
    
    GIOChannel *server_channel = g_io_channel_unix_new(handle->server_fd);
    handle->server_watch_id = g_io_add_watch(server_channel, G_IO_IN, server_accept_callback, handle);
    g_io_channel_unref(server_channel); // Unref, watch holds reference
    
    ble_set_state(handle, BLE_STATE_ADVERTISING);
    return BLE_SUCCESS;
}

static int start_master(ble_handle_t *handle)
{
    if (!handle->config.target_mac) return BLE_ERR_INVALID_PARAM;
    
    bdaddr_t dst_addr;
    if (str2ba(handle->config.target_mac, &dst_addr) < 0) return BLE_ERR_INVALID_PARAM;
    
    handle->client_fd = socket(PF_BLUETOOTH, SOCK_SEQPACKET, BTPROTO_L2CAP);
    if (handle->client_fd < 0) return BLE_ERR_INTERNAL;
    
    struct sockaddr_l2 local_addr;
    memset(&local_addr, 0, sizeof(local_addr));
    local_addr.l2_family = AF_BLUETOOTH;
    local_addr.l2_cid = htobs(ATT_CID);
    local_addr.l2_bdaddr_type = BDADDR_LE_PUBLIC;
    
    if (bind(handle->client_fd, (struct sockaddr *)&local_addr, sizeof(local_addr)) < 0) {
        close(handle->client_fd);
        return BLE_ERR_INTERNAL;
    }
    
    struct sockaddr_l2 remote_addr;
    memset(&remote_addr, 0, sizeof(remote_addr));
    remote_addr.l2_family = AF_BLUETOOTH;
    remote_addr.l2_cid = htobs(ATT_CID);
    bacpy(&remote_addr.l2_bdaddr, &dst_addr);
    remote_addr.l2_bdaddr_type = BDADDR_LE_PUBLIC;
    
    ble_set_state(handle, BLE_STATE_CONNECTING);
    
    if (connect(handle->client_fd, (struct sockaddr *)&remote_addr, sizeof(remote_addr)) < 0) {
        remote_addr.l2_bdaddr_type = BDADDR_LE_RANDOM;
        if (connect(handle->client_fd, (struct sockaddr *)&remote_addr, sizeof(remote_addr)) < 0) {
            close(handle->client_fd);
            ble_set_state(handle, BLE_STATE_ERROR);
            return BLE_ERR_INTERNAL;
        }
    }
    
    ble_set_state(handle, BLE_STATE_CONNECTED);
    
    GIOChannel *client_channel = g_io_channel_unix_new(handle->client_fd);
    handle->client_watch_id = g_io_add_watch(client_channel, G_IO_IN | G_IO_HUP | G_IO_ERR | G_IO_NVAL, 
                   client_data_callback, handle);
    g_io_channel_unref(client_channel); // Unref, watch holds reference
                   
    // Initiate MTU Request
    uint8_t buf[3] = {ATT_OP_MTU_REQ, BLE_MAX_MTU & 0xFF, (BLE_MAX_MTU >> 8) & 0xFF};
    write(handle->client_fd, buf, 3);
    
    return BLE_SUCCESS;
}

ble_error_t ble_start(ble_handle_t *handle)
{
    if (!handle) return BLE_ERR_INVALID_PARAM;
    
    if (handle->config.mode == BLE_MODE_SLAVE) {
        return start_slave(handle);
    } else {
        return start_master(handle);
    }
}

ble_state_t ble_get_state(ble_handle_t *handle)
{
    if (!handle) return BLE_STATE_ERROR;
    pthread_mutex_lock(&handle->lock);
    ble_state_t s = handle->state;
    pthread_mutex_unlock(&handle->lock);
    return s;
}

int ble_is_ready(ble_handle_t *handle)
{
    return ble_get_state(handle) == BLE_STATE_READY;
}

void ble_destroy(ble_handle_t *handle)
{
    if (!handle) return;
    
    ble_stop_loop(handle);
    
    // Remove watches if they exist
    if (handle->server_watch_id > 0) {
        g_source_remove(handle->server_watch_id);
        handle->server_watch_id = 0;
    }
    
    if (handle->client_watch_id > 0) {
        g_source_remove(handle->client_watch_id);
        handle->client_watch_id = 0;
    }
    
    if (handle->client_fd >= 0) close(handle->client_fd);
    if (handle->server_fd >= 0) close(handle->server_fd);
    
    if (handle->main_loop) g_main_loop_unref(handle->main_loop);
    pthread_mutex_destroy(&handle->lock);
    
    free(handle);
}

void ble_run_loop(ble_handle_t *handle)
{
    if (handle && handle->main_loop) {
        handle->stop_flag = 0;
        // Check stop flag in idle loop or just rely on quit
        g_main_loop_run(handle->main_loop);
    }
}

static gboolean quit_loop_callback(gpointer data)
{
    GMainLoop *loop = (GMainLoop *)data;
    g_main_loop_quit(loop);
    return FALSE; // Run once
}

void ble_stop_loop(ble_handle_t *handle)
{
    if (handle && handle->main_loop) {
        handle->stop_flag = 1;
        // Signal safe way: use g_idle_add to quit from loop context
        g_idle_add(quit_loop_callback, handle->main_loop);
        
        // Also try direct quit if loop is running in same thread/context
        if (g_main_loop_is_running(handle->main_loop)) {
             g_main_loop_quit(handle->main_loop);
        }
    }
}
