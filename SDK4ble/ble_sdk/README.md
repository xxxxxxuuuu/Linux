# BLE SDK for Linux (BlueZ)

这是一个基于 BlueZ 和 GLib 的轻量级 BLE SDK，支持主机（Master）和从机（Slave）模式，专为嵌入式 Linux 设备（如 RK3399）设计。

## 目录结构

```
ble_sdk/
├── include/          # 对外 API 头文件
│   ├── ble_sdk.h     # 核心 API
│   ├── ble_types.h   # 数据类型定义
│   ├── ble_error.h   # 错误码
│   └── ble_config.h  # 配置宏
├── src/              # SDK 源代码
│   ├── ble_connection.c
│   ├── ble_transfer.c
│   ├── ble_protocol.c
│   ├── ble_att.c
│   └── ble_internal.h
├── examples/         # 示例程序
│   ├── slave_example.c
│   └── master_example.c
└── Makefile
```

## 依赖

- `libbluetooth-dev` (BlueZ)
- `libglib2.0-dev` (GLib)
- `pkg-config`

在 Ubuntu/Debian 上安装依赖：
```bash
sudo apt-get update
sudo apt-get install libbluetooth-dev libglib2.0-dev pkg-config
```

## 编译

在 `ble_sdk` 目录下执行：

```bash
make
```

这将生成：
1. `libble_sdk.a`: 静态库文件
2. `slave_example`: 从机示例程序
3. `master_example`: 主机示例程序

## 使用说明

### 1. 运行从机示例

从机模式将启动广播，等待主机连接。

```bash
sudo ./slave_example
```

### 2. 运行主机示例

主机模式需要提供目标设备的 MAC 地址。

```bash
sudo ./master_example XX:XX:XX:XX:XX:XX
```

### 3. API 快速上手

#### 初始化

```c
#include "ble_sdk.h"

ble_handle_t *handle = NULL;
ble_config_t config = {0};

// 从机配置
config.mode = BLE_MODE_SLAVE;
config.device_name = "MyBLEDevice";
config.rx_cb = my_receive_callback;
config.state_cb = my_state_callback;

// 创建句柄
ble_create(&config, &handle);

// 启动
ble_start(handle);

// 进入事件循环
ble_run_loop(handle);
```

#### 发送数据

```c
uint8_t data[] = "Hello";
ble_send(handle, data, sizeof(data));
```

#### 协议处理 (ACR-VFOS)

SDK 内置了 ACR-VFOS 协议的打包和解包支持。

```c
// 打包
char out_buf[1024];
ble_proto_pack(MSG_ID_LOGIN, body, len, seq, out_buf, sizeof(out_buf));

// 解包
ble_message_t msg;
ble_proto_unpack(hex_str, len, &msg);
```

## 注意事项

1. **权限**: BLE 操作通常需要 root 权限 (`sudo`)。
2. **线程安全**: SDK 内部使用 `pthread_mutex` 保护状态，但建议回调函数中不要执行耗时操作。
3. **主循环**: SDK 依赖 `GMainLoop`，调用 `ble_run_loop()` 会阻塞当前线程直到 `ble_stop_loop()` 被调用。
