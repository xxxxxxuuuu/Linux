# BLE AOC 动态链接库

BLE AOC 是一个用于 Linux 系统的 BLE (Bluetooth Low Energy) UART 透传动态链接库，支持 ACR-VFOS 协议的数据打包和解包。

## 功能特性

- **双模式支持**: 主机模式（主动连接从机）和从机模式（等待主机连接）
- **ACR-VFOS 协议**: 完整的协议打包和解包功能
- **简洁 API**: 只暴露 6 个核心函数接口
- **回调机制**: 支持连接状态和数据接收回调
- **线程安全**: 接收缓冲区支持多线程访问

## 系统要求

- Linux 系统 (Ubuntu, Debian, 或兼容系统)
- BlueZ 蓝牙协议栈
- GCC 编译器
- 蓝牙设备 (支持 BLE 4.0+)

## 安装依赖

```bash
# Ubuntu/Debian
sudo apt-get install libbluetooth-dev bluetooth bluez

# 确保蓝牙服务运行
sudo systemctl start bluetooth
sudo systemctl enable bluetooth
```

## 编译

```bash
# 编译动态链接库
make

# 编译静态链接库
make static

# 编译示例程序
make example

# 编译所有
make all

# 安装到系统
sudo make install

# 清理
make clean
```

## 核心 API (6个函数)

### 1. ble_aoc_connect - 连接

```c
int ble_aoc_connect(const ble_aoc_config_t *config, 
                    ble_aoc_connect_cb connect_cb,
                    ble_aoc_receive_cb receive_cb);
```

建立 BLE 连接。

**参数:**
- `config`: 连接配置
- `connect_cb`: 连接状态回调 (可为 NULL)
- `receive_cb`: 数据接收回调 (可为 NULL)

**返回:** 成功返回 `BLE_AOC_SUCCESS`，失败返回错误码

### 2. ble_aoc_send - 发送

```c
int ble_aoc_send(const uint8_t *data, int len);
```

发送数据。

**参数:**
- `data`: 要发送的数据
- `len`: 数据长度

**返回:** 成功返回发送的字节数，失败返回错误码

### 3. ble_aoc_receive - 接收

```c
int ble_aoc_receive(uint8_t *buffer, int buffer_size, int timeout_ms);
```

接收数据（阻塞式）。

**参数:**
- `buffer`: 接收缓冲区
- `buffer_size`: 缓冲区大小
- `timeout_ms`: 超时时间 (毫秒)，0=不等待，-1=永久等待

**返回:** 成功返回接收的字节数，超时返回0，失败返回错误码

### 4. ble_aoc_disconnect - 断开

```c
int ble_aoc_disconnect(void);
```

断开 BLE 连接。

**返回:** 成功返回 `BLE_AOC_SUCCESS`

### 5. ble_aoc_pack - 数据打包

```c
int ble_aoc_pack(uint16_t msg_id, uint16_t seq_num,
                 const uint8_t *body, int body_len,
                 uint8_t *output, int output_size);
```

将数据打包为 ACR-VFOS 协议格式。

**参数:**
- `msg_id`: 消息ID
- `seq_num`: 流水号
- `body`: 消息体 (可为 NULL)
- `body_len`: 消息体长度
- `output`: 输出缓冲区
- `output_size`: 缓冲区大小

**返回:** 成功返回打包后的数据长度，失败返回错误码

### 6. ble_aoc_unpack - 数据解包

```c
int ble_aoc_unpack(const uint8_t *data, int len, ble_aoc_message_t *message);
```

解包 ACR-VFOS 协议数据。

**参数:**
- `data`: 原始数据
- `len`: 数据长度
- `message`: 解包后的消息结构体

**返回:** 成功返回 `BLE_AOC_SUCCESS`，失败返回错误码

## 使用示例

### 主机模式

```c
#include "ble_aoc.h"

// 回调函数
void on_receive(const uint8_t *data, int len) {
    printf("收到数据: %d 字节\n", len);
}

int main() {
    // 配置
    ble_aoc_config_t config = {
        .mode = BLE_AOC_MODE_MASTER,
        .target_mac = "AA:BB:CC:DD:EE:FF",
        .service_uuid = 0xFFE0,
        .char_uuid = 0xFFE1,
        .timeout_ms = 10000
    };
    
    // 连接
    int ret = ble_aoc_connect(&config, NULL, on_receive);
    if (ret != BLE_AOC_SUCCESS) {
        printf("连接失败: %s\n", ble_aoc_strerror(ret));
        return 1;
    }
    
    // 发送数据
    const char *msg = "Hello";
    ble_aoc_send((uint8_t*)msg, strlen(msg));
    
    // 接收数据
    uint8_t buf[256];
    int len = ble_aoc_receive(buf, sizeof(buf), 1000);
    
    // 断开
    ble_aoc_disconnect();
    return 0;
}
```

### 从机模式

```c
#include "ble_aoc.h"

int main() {
    ble_aoc_config_t config = {
        .mode = BLE_AOC_MODE_SLAVE,
        .device_name = "MyDevice",
        .service_uuid = 0xFFE0,
        .char_uuid = 0xFFE1,
        .timeout_ms = 30000
    };
    
    // 等待连接
    int ret = ble_aoc_connect(&config, NULL, NULL);
    if (ret != BLE_AOC_SUCCESS) {
        printf("等待连接超时\n");
        return 1;
    }
    
    // 处理事件循环
    while (ble_aoc_is_connected()) {
        ble_aoc_process_events(100);
        // ... 处理业务逻辑
    }
    
    ble_aoc_disconnect();
    return 0;
}
```

### 协议打包/解包

```c
#include "ble_aoc.h"

int main() {
    // 打包
    uint8_t body[] = {0x01, 0x02, 0x03};
    uint8_t packet[256];
    
    int len = ble_aoc_pack(
        BLE_AOC_MSG_REALTIME,  // 消息ID
        1,                      // 流水号
        body,                   // 消息体
        sizeof(body),           // 消息体长度
        packet,                 // 输出缓冲区
        sizeof(packet)          // 缓冲区大小
    );
    
    if (len > 0) {
        printf("打包成功: %d 字节\n", len);
        
        // 解包
        ble_aoc_message_t msg;
        if (ble_aoc_unpack(packet, len, &msg) == BLE_AOC_SUCCESS) {
            printf("消息ID: 0x%04X\n", msg.header.msg_id);
            printf("流水号: %d\n", msg.header.seq_num);
        }
    }
    
    return 0;
}
```

## 编译你的程序

```bash
# 使用当前目录的库
gcc -o myapp myapp.c -L. -lble_aoc -Wl,-rpath,.

# 安装后使用
gcc -o myapp myapp.c -lble_aoc
```

## 运行权限

BLE 操作需要 root 权限或 CAP_NET_ADMIN 能力：

```bash
# 使用 sudo
sudo ./myapp

# 或设置 capabilities
sudo setcap 'cap_net_raw,cap_net_admin+eip' ./myapp
```

## 错误码

| 错误码 | 值 | 说明 |
|--------|-----|------|
| BLE_AOC_SUCCESS | 0 | 成功 |
| BLE_AOC_ERR_INVALID_PARAM | -1 | 无效参数 |
| BLE_AOC_ERR_NOT_CONNECTED | -2 | 未连接 |
| BLE_AOC_ERR_ALREADY_CONN | -3 | 已经连接 |
| BLE_AOC_ERR_CONNECT_FAILED | -4 | 连接失败 |
| BLE_AOC_ERR_SEND_FAILED | -5 | 发送失败 |
| BLE_AOC_ERR_RECV_TIMEOUT | -6 | 接收超时 |
| BLE_AOC_ERR_RECV_FAILED | -7 | 接收失败 |
| BLE_AOC_ERR_PACK_FAILED | -8 | 打包失败 |
| BLE_AOC_ERR_UNPACK_FAILED | -9 | 解包失败 |
| BLE_AOC_ERR_CHECKSUM | -10 | 校验错误 |
| BLE_AOC_ERR_NO_DEVICE | -11 | 未找到蓝牙设备 |
| BLE_AOC_ERR_DISCOVERY | -12 | 服务发现失败 |
| BLE_AOC_ERR_BUFFER_FULL | -13 | 缓冲区已满 |

## 消息ID (ACR-VFOS 协议)

| 消息ID | 值 | 说明 |
|--------|------|------|
| BLE_AOC_MSG_LOGIN | 0x1002 | 机器人登录 |
| BLE_AOC_MSG_REALTIME | 0x1003 | 实时信息上报 |
| BLE_AOC_MSG_CTRL_ACK | 0x1001 | 控制器通用应答 |
| BLE_AOC_MSG_COMMAND | 0x1103 | 后台下发命令 |
| BLE_AOC_MSG_PLATFORM_ACK | 0x1101 | 后台通用应答 |

## 辅助函数

```c
// 获取连接状态
int ble_aoc_is_connected(void);

// 获取当前MTU
int ble_aoc_get_mtu(void);

// 获取错误描述
const char* ble_aoc_strerror(int error_code);

// 获取消息名称
const char* ble_aoc_msg_name(uint16_t msg_id);

// 设置调试输出
void ble_aoc_set_debug(int enable);

// 处理事件循环
int ble_aoc_process_events(int timeout_ms);
```

## 文件结构

```
ble_aoc_lib/
├── ble_aoc.h          # 头文件 (API定义)
├── ble_aoc.c          # 实现文件
├── Makefile           # 编译脚本
├── README.md          # 说明文档
├── example_master.c   # 主机模式示例
├── example_slave.c    # 从机模式示例
└── example_pack.c     # 打包/解包示例
```

## 许可证

MIT License
