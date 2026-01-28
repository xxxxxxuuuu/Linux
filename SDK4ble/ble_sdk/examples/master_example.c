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
    printf("[Master] Received %d bytes: ", len);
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
    printf("[Master] State changed: %d -> %d\n", old, new);
    if (new == BLE_STATE_READY) {
        printf("[Master] Connected and Ready! You can type to send data.\n");
    } else if (new == BLE_STATE_CONNECTING) {
        printf("[Master] Connecting...\n");
    } else if (new == BLE_STATE_ERROR) {
        printf("[Master] Error occurred (Disconnected?)\n");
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
                printf("[Master] Failed to send: %s (%d)\n", ble_strerror(ret), ret);
            } else {
                printf("[Master] Sent: %s\n", buf);
            }
            fflush(stdout);
        }
    }
    return TRUE;
}

int main(int argc, char *argv[])
{
    if (argc < 2) {
        printf("Usage: %s <MAC_ADDRESS> [SERVICE_UUID_HEX] [CHAR_UUID_HEX]\n", argv[0]);
        printf("Example: %s AA:BB:CC:DD:EE:FF\n", argv[0]);
        return 1;
    }

    signal(SIGINT, signal_handler);
    
    ble_config_t config = {0};
    config.mode = BLE_MODE_MASTER;
    config.target_mac = argv[1];
    config.rx_cb = on_data_received;
    config.state_cb = on_state_changed;
    
    // Optional UUID override from command line
    if (argc >= 3) {
        unsigned int uuid;
        sscanf(argv[2], "%x", &uuid);
        config.service_uuid = (uint16_t)uuid;
    }
    if (argc >= 4) {
        unsigned int uuid;
        sscanf(argv[3], "%x", &uuid);
        config.char_uuid = (uint16_t)uuid;
    }
    
    printf("Initializing Master for %s...\n", config.target_mac);
    if (ble_create(&config, &g_handle) != BLE_SUCCESS) {
        fprintf(stderr, "Failed to create BLE handle\n");
        return 1;
    }
    
    if (ble_start(g_handle) != BLE_SUCCESS) {
        fprintf(stderr, "Failed to start BLE (Check MAC or Root perm)\n");
        return 1;
    }
    
    printf("Master started.\n");
    printf("Press Ctrl+C to exit.\n");
    
    // Add Stdin Watch
    GIOChannel *stdin_channel = g_io_channel_unix_new(STDIN_FILENO);
    g_io_add_watch(stdin_channel, G_IO_IN, stdin_callback, NULL);
    
    ble_run_loop(g_handle);
    
    printf("Exiting...\n");
    ble_destroy(g_handle);
    g_io_channel_unref(stdin_channel);
    return 0;
}
