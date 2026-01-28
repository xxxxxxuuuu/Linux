/**
 * BLE AOC 动态链接库
 * 
 * 提供BLE UART透传功能，支持ACR-VFOS协议
 * 
 * 编译: gcc -shared -fPIC -o libble_aoc.so ble_aoc.c -lbluetooth -lglib-2.0 $(pkg-config --cflags glib-2.0)
 * 使用: gcc -o your_app your_app.c -L. -lble_aoc -lbluetooth
 */

#ifndef BLE_AOC_H
#define BLE_AOC_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ======================= 错误码定义 ======================= */
#define BLE_AOC_SUCCESS              0    /* 成功 */
#define BLE_AOC_ERR_INVALID_PARAM   -1    /* 无效参数 */
#define BLE_AOC_ERR_NOT_CONNECTED   -2    /* 未连接 */
#define BLE_AOC_ERR_ALREADY_CONN    -3    /* 已经连接 */
#define BLE_AOC_ERR_CONNECT_FAILED  -4    /* 连接失败 */
#define BLE_AOC_ERR_SEND_FAILED     -5    /* 发送失败 */
#define BLE_AOC_ERR_RECV_TIMEOUT    -6    /* 接收超时 */
#define BLE_AOC_ERR_RECV_FAILED     -7    /* 接收失败 */
#define BLE_AOC_ERR_PACK_FAILED     -8    /* 打包失败 */
#define BLE_AOC_ERR_UNPACK_FAILED   -9    /* 解包失败 */
#define BLE_AOC_ERR_CHECKSUM        -10   /* 校验错误 */
#define BLE_AOC_ERR_NO_DEVICE       -11   /* 未找到蓝牙设备 */
#define BLE_AOC_ERR_DISCOVERY       -12   /* 服务发现失败 */
#define BLE_AOC_ERR_BUFFER_FULL     -13   /* 缓冲区已满 */

/* ======================= 运行模式 ======================= */
#define BLE_AOC_MODE_SLAVE   0    /* 从机模式 (等待连接) */
#define BLE_AOC_MODE_MASTER  1    /* 主机模式 (主动连接) */

/* ======================= 消息ID定义 (ACR-VFOS协议) ======================= */
#define BLE_AOC_MSG_LOGIN        0x1002  /* 机器人登录 */
#define BLE_AOC_MSG_REALTIME     0x1003  /* 实时信息上报 */
#define BLE_AOC_MSG_CTRL_ACK     0x1001  /* 控制器通用应答 */
#define BLE_AOC_MSG_COMMAND      0x1103  /* 后台下发命令 */
#define BLE_AOC_MSG_PLATFORM_ACK 0x1101  /* 后台通用应答 */

/* ======================= 常量定义 ======================= */
#define BLE_AOC_MAX_MTU          512     /* 最大MTU */
#define BLE_AOC_MAX_PAYLOAD      500     /* 最大负载数据长度 */
#define BLE_AOC_PROTOCOL_BUF     1024    /* 协议缓冲区大小 */

/* ======================= 连接配置结构体 ======================= */
typedef struct {
    int mode;                    /* 运行模式: BLE_AOC_MODE_SLAVE 或 BLE_AOC_MODE_MASTER */
    char target_mac[18];         /* 目标MAC地址 (主机模式需要) */
    uint16_t service_uuid;       /* 服务UUID, 默认0xFFE0 */
    uint16_t char_uuid;          /* 特征值UUID, 默认0xFFE1 */
    const char *device_name;     /* 设备名称 (从机模式广播名) */
    int timeout_ms;              /* 连接超时时间(毫秒), 0表示使用默认值 */
} ble_aoc_config_t;

/* ======================= 协议消息头结构体 ======================= */
typedef struct {
    uint16_t msg_id;             /* 消息ID */
    uint16_t body_len;           /* 消息体长度 */
    uint8_t year;                /* 年 (2000+year) */
    uint8_t month;               /* 月 */
    uint8_t day;                 /* 日 */
    uint8_t hour;                /* 时 */
    uint8_t minute;              /* 分 */
    uint8_t second;              /* 秒 */
    uint16_t seq_num;            /* 流水号 */
} ble_aoc_msg_header_t;

/* ======================= 解包后的消息结构体 ======================= */
typedef struct {
    ble_aoc_msg_header_t header; /* 消息头 */
    uint8_t *body;               /* 消息体指针 (指向内部缓冲区) */
    int body_len;                /* 消息体实际长度 */
    uint8_t checksum;            /* 校验码 */
    int valid;                   /* 数据是否有效 */
} ble_aoc_message_t;

/* ======================= 连接状态回调 ======================= */
typedef void (*ble_aoc_connect_cb)(int connected, const char *addr);

/* ======================= 数据接收回调 ======================= */
typedef void (*ble_aoc_receive_cb)(const uint8_t *data, int len);

/* ======================= API函数声明 ======================= */

/**
 * @brief 初始化并建立BLE连接
 * 
 * @param config 连接配置参数
 * @param connect_cb 连接状态回调函数 (可为NULL)
 * @param receive_cb 数据接收回调函数 (可为NULL)
 * @return int 成功返回BLE_AOC_SUCCESS, 失败返回错误码
 * 
 * @note 从机模式下会开始广播并等待连接
 * @note 主机模式下会主动连接目标设备
 * 
 * 示例:
 * @code
 *   ble_aoc_config_t cfg = {
 *       .mode = BLE_AOC_MODE_MASTER,
 *       .target_mac = "AA:BB:CC:DD:EE:FF",
 *       .service_uuid = 0xFFE0,
 *       .char_uuid = 0xFFE1,
 *       .timeout_ms = 5000
 *   };
 *   int ret = ble_aoc_connect(&cfg, NULL, my_receive_callback);
 * @endcode
 */
int ble_aoc_connect(const ble_aoc_config_t *config, 
                    ble_aoc_connect_cb connect_cb,
                    ble_aoc_receive_cb receive_cb);

/**
 * @brief 发送数据
 * 
 * @param data 要发送的数据
 * @param len 数据长度
 * @return int 成功返回发送的字节数, 失败返回错误码
 * 
 * @note 数据会根据MTU自动分片发送
 * @note 可以发送原始数据或已打包的协议数据
 * 
 * 示例:
 * @code
 *   const char *msg = "Hello BLE";
 *   int ret = ble_aoc_send((uint8_t*)msg, strlen(msg));
 * @endcode
 */
int ble_aoc_send(const uint8_t *data, int len);

/**
 * @brief 接收数据 (阻塞式)
 * 
 * @param buffer 接收缓冲区
 * @param buffer_size 缓冲区大小
 * @param timeout_ms 超时时间(毫秒), 0表示不等待, -1表示永久等待
 * @return int 成功返回接收的字节数, 超时返回0, 失败返回错误码
 * 
 * @note 如果已设置接收回调，也可以通过回调获取数据
 * 
 * 示例:
 * @code
 *   uint8_t buf[256];
 *   int len = ble_aoc_receive(buf, sizeof(buf), 1000);
 *   if (len > 0) {
 *       // 处理接收到的数据
 *   }
 * @endcode
 */
int ble_aoc_receive(uint8_t *buffer, int buffer_size, int timeout_ms);

/**
 * @brief 断开BLE连接
 * 
 * @return int 成功返回BLE_AOC_SUCCESS, 失败返回错误码
 * 
 * @note 从机模式下断开后会停止广播
 * @note 主机模式下会断开与从机的连接
 */
int ble_aoc_disconnect(void);

/**
 * @brief 打包数据为ACR-VFOS协议格式
 * 
 * @param msg_id 消息ID (如 BLE_AOC_MSG_LOGIN)
 * @param seq_num 流水号
 * @param body 消息体数据 (可为NULL)
 * @param body_len 消息体长度
 * @param output 输出缓冲区
 * @param output_size 输出缓冲区大小
 * @return int 成功返回打包后的数据长度, 失败返回错误码
 * 
 * @note 自动添加协议标识位、转义处理和校验码
 * @note 时间戳自动使用当前系统时间
 * 
 * 示例:
 * @code
 *   uint8_t body[] = {0x01, 0x02, 0x03};
 *   uint8_t packet[256];
 *   int len = ble_aoc_pack(BLE_AOC_MSG_REALTIME, 1, body, 3, packet, sizeof(packet));
 *   if (len > 0) {
 *       ble_aoc_send(packet, len);
 *   }
 * @endcode
 */
int ble_aoc_pack(uint16_t msg_id, uint16_t seq_num,
                 const uint8_t *body, int body_len,
                 uint8_t *output, int output_size);

/**
 * @brief 解包ACR-VFOS协议数据
 * 
 * @param data 接收到的原始数据
 * @param len 数据长度
 * @param message 解包后的消息结构体 (输出)
 * @return int 成功返回BLE_AOC_SUCCESS, 失败返回错误码
 * 
 * @note 自动进行转义还原和校验码验证
 * @note message->body指向内部静态缓冲区，下次调用会覆盖
 * 
 * 示例:
 * @code
 *   ble_aoc_message_t msg;
 *   if (ble_aoc_unpack(recv_data, recv_len, &msg) == BLE_AOC_SUCCESS) {
 *       printf("消息ID: 0x%04X\n", msg.header.msg_id);
 *       printf("消息体长度: %d\n", msg.body_len);
 *   }
 * @endcode
 */
int ble_aoc_unpack(const uint8_t *data, int len, ble_aoc_message_t *message);

/* ======================= 辅助函数 ======================= */

/**
 * @brief 获取当前连接状态
 * 
 * @return int 1-已连接, 0-未连接
 */
int ble_aoc_is_connected(void);

/**
 * @brief 获取当前MTU值
 * 
 * @return int MTU值
 */
int ble_aoc_get_mtu(void);

/**
 * @brief 获取错误码对应的描述字符串
 * 
 * @param error_code 错误码
 * @return const char* 错误描述
 */
const char* ble_aoc_strerror(int error_code);

/**
 * @brief 获取消息ID对应的名称
 * 
 * @param msg_id 消息ID
 * @return const char* 消息名称
 */
const char* ble_aoc_msg_name(uint16_t msg_id);

/**
 * @brief 设置调试输出开关
 * 
 * @param enable 1-开启调试输出, 0-关闭
 */
void ble_aoc_set_debug(int enable);

/**
 * @brief 处理事件循环 (非阻塞)
 * 
 * @param timeout_ms 等待时间(毫秒)
 * @return int 处理的事件数量
 * 
 * @note 如果不使用回调方式，需要定期调用此函数处理BLE事件
 */
int ble_aoc_process_events(int timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* BLE_AOC_H */
