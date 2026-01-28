#ifndef BLE_CONFIG_H
#define BLE_CONFIG_H

// Default Configuration Macros

#define BLE_DEFAULT_MTU 23
#define BLE_MAX_MTU 512

#define BLE_DEFAULT_DEVICE_NAME "RK3399-UART"

// UUID Defaults
#define UUID_PRIMARY_SERVICE      0x2800
#define UUID_CHARACTERISTIC       0x2803
#define UUID_CCC_DESC             0x2902
#define UUID_UART_SERVICE_DEFAULT 0xFFE0
#define UUID_UART_CHAR_DEFAULT    0xFFE1

// Protocol Constants
#define PROTOCOL_FLAG       0x7e   
#define PROTOCOL_ESCAPE     0x7d    
#define PROTOCOL_ESCAPE_7E  0x02   
#define PROTOCOL_ESCAPE_7D  0x01   

#define MSG_ID_LOGIN        0x1002 
#define MSG_ID_REALTIME     0x1003  
#define MSG_ID_CTRL_ACK     0x1001  
#define MSG_ID_COMMAND      0x1103  
#define MSG_ID_PLATFORM_ACK 0x1101  

#define PROTOCOL_BUF_SIZE   512

#endif // BLE_CONFIG_H
