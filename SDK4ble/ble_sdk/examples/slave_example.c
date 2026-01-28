#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <glib.h>
#include "ble_sdk.h"

static ble_handle_t *g_handle = NULL;

void signal_handler(int sig)
{
    printf("\nStopping...\n");
    if (g_handle) {
        ble_stop_loop(g_handle);
    }
}

void on_data_received(const uint8_t *data, int len, void *user_data)
{
    printf("[Slave] Received %d bytes: ", len);
    // Print as string if printable
    int printable = 1;
    for (int i = 0; i < len; i++) {
        if (data[i] < 32 || data[i] > 126) {
            printable = 0;
            break;
        }
    }
    
    if (printable) {
        printf("\"%.*s\"\n", len, data);
    } else {
        for(int i=0; i<len; i++) printf("%02X ", data[i]);
        printf("\n");
    }
}

void on_state_changed(ble_state_t old, ble_state_t new, void *user_data)
{
    printf("[Slave] State changed: %d -> %d\n", old, new);
    if (new == BLE_STATE_CONNECTED) {
        printf("[Slave] Master connected!\n");
    } else if (new == BLE_STATE_ADVERTISING) {
        printf("[Slave] Advertising started. Waiting for connection...\n");
    } else if (new == BLE_STATE_ERROR) { // Using ERROR/DISCONNECTED state
        printf("[Slave] Disconnected. Restarting advertising...\n");
        // Note: SDK currently stays in error state or needs restart logic.
        // For simple example, we just exit or user needs to restart.
        // In a real app, you might want to call ble_start again or reset.
    }
}

static gboolean stdin_callback(GIOChannel *channel, GIOCondition condition, gpointer user_data)
{
    char buf[256];
    GIOStatus status = g_io_channel_read_chars(channel, buf, sizeof(buf)-1, NULL, NULL);
    
    if (status == G_IO_STATUS_NORMAL) {
        buf[sizeof(buf)-1] = 0;
        int len = strlen(buf);
        if (len > 0 && buf[len-1] == '\n') {
            buf[len-1] = '\0';
            len--;
        }
        
        if (len > 0) {
            int ret = ble_send(g_handle, (uint8_t*)buf, len);
            if (ret < 0) {
                printf("[Slave] Failed to send: %s (%d)\n", ble_strerror(ret), ret);
            } else {
                printf("[Slave] Sent: %s\n", buf);
            }
            fflush(stdout);
        }
    }
    return TRUE;
}

int main()
{
    signal(SIGINT, signal_handler);
    
    ble_config_t config = {0};
    config.mode = BLE_MODE_SLAVE;
    config.device_name = "RK3399-UART"; // Same as original
    config.rx_cb = on_data_received;
    config.state_cb = on_state_changed;
    
    printf("Initializing Slave...\n");
    if (ble_create(&config, &g_handle) != BLE_SUCCESS) {
        fprintf(stderr, "Failed to create BLE handle\n");
        return 1;
    }
    
    if (ble_start(g_handle) != BLE_SUCCESS) {
        fprintf(stderr, "Failed to start BLE (Need sudo?)\n");
        return 1;
    }
    
    printf("Slave started.\n");
    printf("Press Ctrl+C to exit.\n");
    printf("Type and Enter to send data to Master (when connected and subscribed).\n");
    
    // Add Stdin Watch
    GIOChannel *stdin_channel = g_io_channel_unix_new(STDIN_FILENO);
    g_io_add_watch(stdin_channel, G_IO_IN, stdin_callback, NULL);
    
    ble_run_loop(g_handle);
    
    printf("Exiting...\n");
    ble_destroy(g_handle);
    g_io_channel_unref(stdin_channel);
    return 0;
}
