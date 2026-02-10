# RK3399 Linux 开发完整指南

本文档涵盖 RK3399 开发板在 Ubuntu 24.04 环境下的完整开发流程，包括 SDK 编译环境搭建、SPI 转 CAN 驱动配置、蓝牙通信、串口管理等功能的实现与调试。

---

## 第一部分：SDK 编译环境配置

### 1.1 依赖包兼容性说明

由于 Ubuntu 24.04 相比早期版本移除了大量过时的包，原始 RK3399 SDK 文档（rk3399-linux使用指导文档-20230321.pdf）中的依赖安装命令无法直接使用，需要进行包替换和兼容性处理。

**原始依赖安装命令（仅供参考）：**

```bash
sudo apt-get install repo git-core gitk git-gui gcc-arm-linux-gnueabihf
sudo apt-get install device-tree-compiler gcc-aarch64-linux-gnu mtools parted
sudo apt-get install libudev-dev libusb-1.0-0-dev python-linaro-image-tools
sudo apt-get install linaro-image-tools autoconf autotools-dev libsigsegv2 m4
sudo apt-get install intltool libdrm-dev curl sed make binutils build-essential gcc
sudo apt-get install g++ bash patch gzip bzip2 perl tar cpio python unzip rsync flex
sudo apt-get install bc wget libncurses5 libqt4-dev libglib2.0-dev libgtk2.0-dev
sudo apt-get install libglade2-dev cvs git mercurial rsync openssh-client subversion
sudo apt-get install asciidoc w3m dblatex graphviz python-matplotlib libc6:i386
sudo apt-get install libssl-dev texinfo genext2fs u-boot-tools expect patchelf
sudo apt-get install chrpath gawk diffstat binfmt-support qemu-user-static live-build
sudo apt-get install bison fakeroot cmake gcc-multilib g++-multilib python3-pip
sudo apt-get install libncurses5-dev python3-pyelftools dpkg-dev
```

### 1.2 不可用的包（直接跳过）

以下包在 Ubuntu 24.04 中已完全移除，无法安装且无需安装：

- **python-linaro-image-tools**：Linaro 镜像工具（Python 2 版本）
- **linaro-image-tools**：已废弃的工具集

### 1.3 需要替换的包

| 原始包名 | Ubuntu 24.04 替代包 | 说明 |
|----------|---------------------|------|
| `python` | `python-is-python3` | 创建 `/usr/bin/python` → `python3` 的符号链接 |
| `libncurses5` | `libncurses-dev` | ncurses6 开发库（向后兼容） |
| `libncurses5-dev` | `libncurses-dev` | apt 会自动映射到新版本 |
| `libqt4-dev` | `qtbase5-dev` | Qt5 开发库替代 Qt4 |
| `python-matplotlib` | `python3-matplotlib` | Python 3 版本的绘图库 |
| `git-core` | `git` | apt 会自动映射（git-core 已被废弃） |

### 1.4 gcc-multilib 冲突问题

**问题背景：**

在 Ubuntu 24.04 的 GCC 13/14 环境下，以下三个包存在**包级别的冲突**，无法同时安装：

| 包名 | 用途 |
|------|------|
| `gcc-multilib` | 让 x86_64 GCC 能编译 32 位 x86 程序（`-m32` 选项） |
| `gcc-aarch64-linux-gnu` | ARM64 交叉编译器，用于编译 RK3399 的内核、U-Boot 等 |
| `gcc-arm-linux-gnueabihf` | ARM32 交叉编译器，用于编译 32 位 ARM 程序 |

**解决方案：**

**放弃 `gcc-multilib` 和 `g++-multilib`，优先保留 ARM 交叉编译器。**

RK3399 开发主要需要 ARM64/ARM32 交叉编译能力，几乎不需要在 x86_64 主机上编译 32 位 x86 程序，因此这个取舍是合理的。

**实测结论：**

目前未发现因缺少 multilib 导致的编译问题，但后续如遇到特殊需求，可考虑使用 Docker 容器或虚拟机隔离环境。

### 1.5 额外需要安装的包

除了替换包之外，还需要补充以下依赖：

- **lz4**：内核压缩/解压工具
- **libgmp-dev**：GNU 多精度运算库
- **libmpc-dev**：复数运算库
- **libmpfr-dev**：浮点运算库

### 1.6 完整安装流程

**步骤 1：启用 32 位架构支持**

部分工具（如 `libc6:i386`）需要 32 位架构支持：

```bash
sudo dpkg --add-architecture i386
sudo apt update
```

**步骤 2：安装所有依赖**

```bash
sudo apt-get install -y \
    repo git gitk git-gui \
    gcc-arm-linux-gnueabihf gcc-aarch64-linux-gnu \
    device-tree-compiler mtools parted \
    libudev-dev libusb-1.0-0-dev \
    autoconf autotools-dev libsigsegv2 m4 \
    intltool libdrm-dev curl sed make binutils \
    build-essential gcc g++ bash patch gzip bzip2 \
    perl tar cpio python-is-python3 unzip rsync flex \
    bc wget libglib2.0-dev libgtk2.0-dev libglade2-dev \
    cvs mercurial openssh-client subversion \
    asciidoc w3m dblatex graphviz \
    libssl-dev texinfo genext2fs u-boot-tools \
    expect patchelf chrpath gawk diffstat \
    binfmt-support qemu-user-static live-build \
    bison fakeroot cmake \
    libncurses-dev \
    python3-pip python3-pyelftools python3-matplotlib dpkg-dev \
    libc6:i386 \
    qtbase5-dev \
    lz4 libgmp-dev libmpc-dev libmpfr-dev
```

**步骤 3：验证关键工具**

```bash
echo "=== 验证编译环境 ==="
echo -n "ARM64 交叉编译器: "; aarch64-linux-gnu-gcc --version | head -1
echo -n "ARM32 交叉编译器: "; arm-linux-gnueabihf-gcc --version | head -1
echo -n "Device Tree 编译器: "; dtc --version
echo -n "Python: "; python --version
echo -n "QEMU: "; qemu-aarch64-static --version | head -1
echo -n "LZ4: "; lz4 --version | head -1
echo -n "Repo: "; which repo
```

---

## 第二部分：内核编译常见问题

### 2.1 Device Tree 语法错误

**错误示例：**

```bash
==========================================
          Start building kernel
==========================================
+ make -C /home/alley/Desktop/SDK_mcp2515/kernel/ -j9 CROSS_COMPILE=/home/alley/Desktop/SDK_mcp2515/prebuilts/gcc/linux-x86/aarch64/gcc-arm-10.3-2021.07-x86_64-aarch64-none-linux-gnu/bin/aarch64-none-linux-gnu- ARCH=arm64 rockchip_linux_defconfig
make: Entering directory '/home/alley/Desktop/SDK_mcp2515/kernel'
#
# No change to .config
#
make: Leaving directory '/home/alley/Desktop/SDK_mcp2515/kernel'
+ make -C /home/alley/Desktop/SDK_mcp2515/kernel/ -j9 CROSS_COMPILE=/home/alley/Desktop/SDK_mcp2515/prebuilts/gcc/linux-x86/aarch64/gcc-arm-10.3-2021.07-x86_64-aarch64-none-linux-gnu/bin/aarch64-none-linux-gnu- ARCH=arm64 rk3399/rd-rk3399.img
make: Entering directory '/home/alley/Desktop/SDK_mcp2515/kernel'
  DTC     arch/arm64/boot/dts/rockchip/rk3399/rd-rk3399.dtb
Error: arch/arm64/boot/dts/rockchip/rk3399/rd-rk3399.dts:184.27-28 syntax error
FATAL ERROR: Unable to parse input tree
make[2]: *** [scripts/Makefile.lib:381: arch/arm64/boot/dts/rockchip/rk3399/rd-rk3399.dtb] Error 1
make[1]: *** [Makefile:1477: rockchip/rk3399/rd-rk3399.dtb] Error 2
make[1]: *** Waiting for unfinished jobs....
  CALL    scripts/atomic/check-atomics.sh
  CALL    scripts/checksyscalls.sh
make: *** [arch/arm64/Makefile:214: rk3399/rd-rk3399.img] Error 2
make: Leaving directory '/home/alley/Desktop/SDK_mcp2515/kernel'
ERROR: Running /home/alley/Desktop/SDK_mcp2515/device/rockchip/common/build-hooks/10-kernel.sh - run_command failed!
ERROR: exit code 2 from line 36:
    $@
ERROR: call stack:
    build-helper: run_command(36)
    10-kernel.sh: do_build(61)
    10-kernel.sh: build_hook(252)
    build-helper: try_func(63)
    build-helper: try_hook(95)
    build-helper: source(175)
    10-kernel.sh: main(327)
ERROR: Running /home/alley/Desktop/SDK_mcp2515/device/rockchip/common/build-hooks/10-kernel.sh - try_func build_hook kernel failed!
ERROR: exit code 2 from line 67:
    build_hook
ERROR: call stack:
    build-helper: try_func(67)
    build-helper: try_hook(95)
    build-helper: source(175)
    10-kernel.sh: main(327)
ERROR: Running ./build.sh - run_hooks build kernel failed!
ERROR: exit code 2 from line 256:
    /home/alley/Desktop/SDK_mcp2515/device/rockchip/common/build-hooks/10-kernel.sh build kernel
ERROR: call stack:
    build.sh: run_hooks(256)
    build.sh: run_build_hooks(275)
    build.sh: main(649)
    build.sh: main(660)
ERROR: Running ./build.sh - run_build_hooks build kernel failed!
ERROR: exit code 2 from line 278:
    build
ERROR: call stack:
    build.sh: run_build_hooks(278)
    build.sh: main(649)
    build.sh: main(660)
```

**解决方案：**

Device Tree (DTS) 编译错误通常由以下原因引起：

1. **语法错误**：缺少分号、括号不匹配、引用了不存在的节点等
2. **标签引用错误**：引用了未定义的标签（label）
3. **属性值格式错误**：数值、字符串格式不正确

**调试方法：**

建议不要直接替换 DTS 文件，而是在原有文件基础上修改，以保持原有结构的完整性。

查看编译日志中的具体错误行号：

```bash
./build.sh kernel 2>&1 | tail -100
```

找到类似 `Reference to non-existent node or Label "spi1nocs0"` 这样的错误，然后：

1. 检查对应芯片的设备树源文件
2. 确认引用的节点或标签是否存在
3. 检查 `interrupt-parent` 等属性是否指向了正确的 GPIO 控制器

**注意事项：**

- DTS 中的节点引用必须与芯片手册一致
- `interrupt-parent` 需要指向正确的 GPIO bank（如 `&gpio0`、`&gpio4` 等）
- 中断类型必须正确（如 `IRQ_TYPE_LEVEL_LOW`、`IRQ_TYPE_EDGE_FALLING` 等）

---

## 第三部分：系统启动与固件烧写问题

### 3.1 Loader 模式异常问题

**问题现象：**

进入 Loader 模式后未烧写固件就直接拔插 USB，导致系统异常：
- WLAN 模块消失
- `ifconfig -a` 无法找到 `wlan0`
- 网络功能异常

**原因分析：**

Loader 模式是一种特殊的启动状态，系统在这种状态下会加载部分临时配置。如果在此状态下非正常退出（如直接拔插 USB），会导致设备树配置或驱动加载状态异常。

**临时解决方案：**

1. 重新进入 Loader 模式
2. 正常拔插 USB（或执行一次完整的烧写流程）
3. 系统会重置到默认状态

**根本解决方案：**

WiFi 模块状态不稳定通常需要重新编译完整固件并使用**固件升级**功能进行全局更新，而非分区烧写。

### 3.2 分区烧写导致的 WLAN 问题

**问题描述：**

只烧写 Boot 分区会导致 WLAN 无法启动，原因未明确，但推测与驱动加载顺序或设备树配置有关。

**建议方案：**

- **避免分区烧写**：建议使用完整固件烧写
- **全局编译**：修改任何关键配置后，执行完整的 SDK 编译流程
- **固件升级**：使用固件升级工具而非分区烧写工具

---

## 第四部分：MCP2515 SPI 转 CAN 驱动配置

### 4.1 驱动集成与内核配置

MCP2515 是一款独立的 CAN 控制器芯片，通过 SPI 接口与 RK3399 通信。驱动集成需要以下步骤：

**步骤 1：确认驱动已编入内核**

检查内核 Makefile，确保 `mcp251x` 驱动被编译：

```bash
dmesg | grep -i mcp
```

**成功示例：**

```bash
rpdzkj@ubuntu2404:~/bluetooth$ dmesg | grep -i mcp
[    4.956751] mcp251x spi0.0 can0: MCP2515 successfully initialized.
```

**失败示例（Error 110 - 超时）：**

```bash
rpdzkj@ubuntu2404:~$ dmesg | grep -i mcp
[    6.748987] mcp251x spi0.0: MCP251x didn't enter in conf mode after reset
[    6.749063] mcp251x spi0.0: Probe failed, err=110
[    6.749105] mcp251x: probe of spi0.0 failed with error -110
```

Error 110 表示 SPI 通信超时，通常由以下原因引起：
- MCP2515 芯片未正常工作（供电、晶振问题）
- SPI 信号线连接异常
- **电平转换芯片故障**（最常见）

### 4.2 设备树配置

设备树需要配置两个关键部分：**晶振时钟**和 **SPI 从设备节点**。

**晶振配置（在根节点或合适位置添加）：**

```bash
osc_8m: osc8m {
    compatible = "fixed-clock";
    #clock-cells = <0>;
    clock-frequency = <8000000>;
};
```

**SPI1 从设备配置（在 `&spi1` 节点中）：**

```bash
&spi1 {
    status = "okay";
    /* 重新定义引脚配置，CS1 用作 GPIO */
    pinctrl-names = "default";
    pinctrl-0 = <&spi1_clk &spi1_tx &spi1_rx &spi1_cs0>;
    
    spi2can: mcp2515@0 {
        compatible = "microchip,mcp2515";
        reg = <0>;
        clocks = <&osc_8m>;
        interrupt-parent = <&gpio0>;
        interrupts = <RK_PB0 IRQ_TYPE_LEVEL_LOW>;
        // vdd-supply = <&reg5v0>;
        // xceiver-supply = <&reg5v0>;
        spi-max-frequency = <10000000>;
    };
};
```

**配置说明：**

- `status = "okay"`：启用 SPI1 控制器
- `reg = <0>`：MCP2515 是 SPI1 的第 0 个从设备
- `clocks = <&osc_8m>`：引用 8MHz 晶振时钟
- `interrupt-parent = <&gpio0>`：中断来自 GPIO0 控制器
- `interrupts = <RK_PB0 IRQ_TYPE_LEVEL_LOW>`：使用 GPIO0_B0，低电平触发
- `spi-max-frequency`：SPI 时钟频率（不超过 10MHz）

**修改后的编译流程：**

```bash
./build.sh kernel
```

### 4.3 硬件问题排查（电平转换芯片）

**问题现象：**

- `dmesg` 显示 Error 110（超时）
- MCP2515 TX 引脚能发送数据（示波器可见）
- RX 引脚无返回信号

**排查方法：**

1. **手动触发驱动重新绑定：**

```bash
echo "spi0.0" | sudo tee /sys/bus/spi/drivers/mcp251x/bind
```

观察 `dmesg` 输出，确认 MCP2515 是否有响应。

2. **使用示波器或逻辑分析仪：**
   - 检查 SPI 总线上的 MOSI、MISO、SCLK 信号
   - 确认 MCP2515 的 SO（MISO）引脚是否有输出
   - 如果 MCP2515 有输出但 RK3399 未收到，则**电平转换芯片故障**

**成功状态：**

```bash
rpdzkj@ubuntu2404:~$ dmesg | grep -i mcp
[    5.439850] mcp251x spi0.0 can0: MCP2515 successfully initialized.
```

```bash
rpdzkj@ubuntu2404:~$ ifconfig -a
can0: flags=128<NOARP>  mtu 16
        unspec 00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00  txqueuelen 10  (UNSPEC)
        RX packets 0  bytes 0 (0.0 B)
        RX errors 0  dropped 0  overruns 0  frame 0
        TX packets 0  bytes 0 (0.0 B)
        TX errors 0  dropped 0 overruns 0  carrier 0  collisions 0
```

---

## 第五部分：C 语言编译环境配置

### 5.1 GCC 编译器安装与修复

**问题现象：**

系统缺少 GCC 编译器或核心库损坏，导致无法编译 C 程序。

**解决流程：**

**步骤 1：解锁所有被固定的包**

```bash
sudo apt-mark unhold $(dpkg --get-selections | grep hold | awk '{print $1}')
```

**步骤 2：强制更新软件源**

```bash
sudo apt update --fix-missing
```

**步骤 3：强制安装核心依赖包**

如果遇到 `gcc-14-base` 缺失：

```bash
sudo apt install -y gcc-14-base=14.2.0-4ubuntu2~24.04 --force-yes
```

**步骤 4：修复所有损坏的依赖**

```bash
sudo apt --fix-broken install -y
```

**步骤 5：重新安装基础编译器套件**

```bash
sudo apt install -y build-essential gcc g++
```

### 5.2 系统头文件缺失问题

**问题现象：**

编译时提示找不到 `sys/socket.h` 或其他系统头文件：

```bash
ls -la /usr/include/sys/socket.h
# 结果：socket.h 不存在
```

**解决方案：**

安装 libc6 开发包：

```bash
sudo apt install libc6-dev -y
```

如果失败，强制重新安装：

```bash
sudo apt install --reinstall libc6-dev -y
```

### 5.3 蓝牙开发库

如果需要开发蓝牙应用程序（如 BLE 通信），需要安装以下库：

```bash
sudo apt-get update
sudo apt-get install libbluetooth-dev libglib2.0-dev pkg-config
```

### 5.4 特殊系统的头文件路径问题

**问题现象：**

头文件不在常规的 `/usr/include/sys/` 下，而是在架构特定的目录中（如定制系统）。

**实际路径：**

```
/usr/include/aarch64-linux-gnu/sys/
```

**解决方案：**

编译时指定头文件搜索路径：

```bash
gcc -I/usr/include/aarch64-linux-gnu -o output source.c
```

或在代码中使用相对路径：

```c
#include <aarch64-linux-gnu/sys/socket.h>
```

---

## 第六部分：SPI 转 CAN 应用层使用

### 6.1 CAN 接口配置

**前置检查：**

确认 CAN 接口已初始化：

```bash
rpdzkj@ubuntu2404:~$ ifconfig -a
can0: flags=128<NOARP>  mtu 16
        unspec 00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00  txqueuelen 10  (UNSPEC)
        RX packets 0  bytes 0 (0.0 B)
        RX errors 0  dropped 0  overruns 0  frame 0
        TX packets 0  bytes 0 (0.0 B)
        TX errors 0  dropped 0 overruns 0  carrier 0  collisions 0
```

**步骤 1：关闭 CAN 接口**

```bash
ip link set can0 down
```

**步骤 2：设置波特率**

```bash
ip link set can0 type can bitrate 250000
```

常见波特率：125000、250000、500000、1000000（单位：bps）

**步骤 3：启动 CAN 接口**

```bash
ip link set can0 up
```

### 6.2 使用 CAN 分析仪软件

**工具说明：**

- **CANPro 软件**：Windows 下的 CAN 总线分析工具
- **资料位置**：机制科技/CAN分析仪资料20250618

**使用方法：**

1. 连接 CAN 分析仪硬件
2. 打开 CANPro 软件
3. 配置波特率（需与设备一致）
4. 监控 CAN 总线数据

### 6.3 使用自定义程序收发数据

**程序说明：**

- **源代码**：`spi2can2.c`
- **依赖库**：Linux 官方 SocketCAN 库

**1. 接收 CAN 数据（实时打印）：**

```bash
sudo ./spi2can/spi2can2 can0 recv -l
```

![](docs/recv.png)

**2. 发送 CAN 数据：**

```bash
sudo ./spi2can/spi2can2 can0 send 123#aabbccdd
```

格式说明：
- `123`：CAN ID（十六进制）
- `#`：分隔符
- `aabbccdd`：数据（最多 8 字节）

![](docs/send.png)

**3. 接收数据并保存到文件：**

```bash
sudo ./spi2can/spi2can2 can0 recv -l -f ~/spi2can/test.txt
```

![](docs/recv_f.png)
![](docs/txt.png)

---

## 第七部分：蓝牙低功耗（BLE）通信

### 7.1 主机端配置

**硬件准备：**

使用 CP210x USB 转串口模块连接蓝牙模块。

**驱动安装：**

```bash
CP210x_VCP_Windows
```

安装驱动后，Windows 会识别出虚拟串口（如 COM3）。

### 7.2 主机端 AT 命令配置

**步骤 1：检查蓝牙模块是否正常工作**

打开串口调试助手（如 SSCOM），发送：

```
AT
```

正常响应：

```
OK
```

**步骤 2：扫描 BLE 设备**

```
AT+SCAN
```

响应示例（会显示设备 MAC 地址和名称，查找包含 `rk3399` 字样的设备）：

```
+SCAN: 001122334455, rk3399_dev, -45
```

**步骤 3：连接目标设备**

```
AT+CON<地址>
```

示例：

```
AT+CON001122334455
```

**步骤 4：配置主机服务号和特征值**

根据从机（RK3399）的服务配置，设置主机的服务 UUID 和特征值 UUID（通常为 `FFE0` 和 `FFE1`）。

**步骤 5：测试发送数据**

在串口助手中直接输入数据，数据会通过 BLE 发送到从机。

### 7.3 从机端（RK3399）配置

**可执行文件位置：**

板端已编译好可执行文件，赋予执行权限后即可使用。

**连接示例：**

![](docs/connect.png)

**串口调试助手界面：**

![](docs/COM.png)

---

## 第八部分：Windows .NET 上位机界面

### 8.1 功能说明

基于 .NET Framework 开发的 BLE 主机控制程序，功能包括：
- 扫描 BLE 设备
- 自动连接指定设备
- 一键配置服务号（FFE0）和通道（FFE1）
- 主从双向通信

### 8.2 使用流程

**步骤 1：扫描设备**

![](docs/scan.png)

点击"扫描"按钮，程序会列出附近所有 BLE 设备。

**步骤 2：一键配置**

![](docs/peizhi.png)

选择目标设备后，点击"一键配置"，程序会自动设置：
- Service UUID: `FFE0`
- Characteristic UUID: `FFE1`

**步骤 3：主机发送数据**

![](docs/m2s.png)

在发送框中输入数据，点击"发送"。

**步骤 4：从机发送数据**

![](docs/s2m.png)

从机（RK3399）发送的数据会显示在接收框中。

---

## 第九部分：VNC 远程桌面配置

### 9.1 安装 x11vnc

```bash
sudo apt update
sudo apt install x11vnc -y
```

### 9.2 设置 VNC 密码

```bash
# 创建密码文件目录
mkdir -p ~/.vnc

# 设置密码（会提示输入两次密码）
x11vnc -storepasswd
```

### 9.3 测试启动 VNC

**检查认证文件：**

```bash
ls /var/run/slim.auth
```

如果文件存在，执行：

```bash
x11vnc -display :0 -auth /var/run/slim.auth -forever -rfbauth ~/.vnc/passwd -rfbport 5900 -shared
```

### 9.4 配置开机自启动

**创建 systemd 服务文件：**

```bash
sudo nano /etc/systemd/system/x11vnc.service
```

**写入以下内容：**

```bash
[Unit]
Description=Start x11vnc at startup (Systemd)
After=multi-user.target display-manager.service

[Service]
Type=simple
# 使用 root 权限以读取 /var/run/slim.auth
User=root

# 核心启动命令
# 注意：不要添加 '-bg' 参数，否则会导致 Systemd 无限重启
ExecStart=/usr/bin/x11vnc -display :0 -auth /var/run/slim.auth -forever -rfbauth /home/rpdzkj/.vnc/passwd -rfbport 5900 -shared

# 故障自动重启机制
Restart=always
RestartSec=3

[Install]
WantedBy=multi-user.target
```

**启用服务：**

```bash
# 重载 Systemd 配置文件
sudo systemctl daemon-reload

# 设置开机自启动
sudo systemctl enable x11vnc.service

# 立即启动服务
sudo systemctl start x11vnc.service
```

**验证状态：**

```bash
sudo systemctl status x11vnc.service
```

正常输出示例：

```
● x11vnc.service - Start x11vnc at startup.
     Loaded: loaded (/etc/systemd/system/x11vnc.service; enabled; preset: enabled)
     Active: active (running) since Tue 2026-02-10 08:03:20 CST; 8h ago
   Main PID: 1481 (x11vnc)
      Tasks: 1 (limit: 4559)
     Memory: 35.2M
        CPU: 30.794s
     CGroup: /system.slice/x11vnc.service
             └─1481 /usr/bin/x11vnc -display :0 -auth /var/run/slim.auth -forever -rfbauth /home/rpdzkj/.vnc/passwd -r
```

绿色 `active (running)` 表示服务正常运行。

---

## 第十部分：USB 转串口模块固定端口配置

### 10.1 CH9114 八路 RS485 模块

**步骤 1：获取端口接口信息**

```bash
# 获取每个端口的详细信息
for i in 0 1 2 3 4 5 6 7; do
    echo "=== ttyCH9344USB$i ==="
    udevadm info -a -n /dev/ttyCH9344USB$i 2>/dev/null | grep -E "(KERNEL==|KERNELS==|ATTRS{idVendor}|ATTRS{idProduct})" | head -10
done
```

**记录每个端口的 `KERNELS` 值（接口号），例如：**

| 端口 | 接口号 (KERNELS) | 说明 |
|------|------------------|------|
| ttyCH9344USB0 | 1-1.1:1.0 | 端口 0 |
| ttyCH9344USB1 | 1-1.1:1.2 | 端口 1 |
| ttyCH9344USB2 | 1-1.1:1.4 | 端口 2 |

**步骤 2：创建 udev 规则**

```bash
sudo tee /etc/udev/rules.d/99-rs485-ch9114.rules << 'EOF'
# ============================================================
# CH9114 八路 RS485 适配器固定端口规则
# 根据实际 udevadm info 输出修改 KERNELS 值
# ============================================================

# 接口 x.0 -> rs485_4
SUBSYSTEM=="tty", KERNEL=="ttyCH9344USB*", KERNELS=="1-1.1:1.0", \
    SYMLINK+="rs485_4", MODE="0666"

# 接口 x.2 -> rs485_5
SUBSYSTEM=="tty", KERNEL=="ttyCH9344USB*", KERNELS=="1-1.1:1.2", \
    SYMLINK+="rs485_5", MODE="0666"

# 接口 x.4 -> rs485_6
SUBSYSTEM=="tty", KERNEL=="ttyCH9344USB*", KERNELS=="1-1.1:1.4", \
    SYMLINK+="rs485_6", MODE="0666"

# 接口 x.6 -> rs485_7
SUBSYSTEM=="tty", KERNEL=="ttyCH9344USB*", KERNELS=="1-1.1:1.6", \
    SYMLINK+="rs485_7", MODE="0666"

# 接口 x.8 -> rs485_8
SUBSYSTEM=="tty", KERNEL=="ttyCH9344USB*", KERNELS=="1-1.1:1.8", \
    SYMLINK+="rs485_8", MODE="0666"

# 接口 x.10 -> rs485_9
SUBSYSTEM=="tty", KERNEL=="ttyCH9344USB*", KERNELS=="1-1.1:1.10", \
    SYMLINK+="rs485_9", MODE="0666"

# 接口 x.12 -> rs485_10
SUBSYSTEM=="tty", KERNEL=="ttyCH9344USB*", KERNELS=="1-1.1:1.12", \
    SYMLINK+="rs485_10", MODE="0666"

# 接口 x.14 -> rs485_11
SUBSYSTEM=="tty", KERNEL=="ttyCH9344USB*", KERNELS=="1-1.1:1.14", \
    SYMLINK+="rs485_11", MODE="0666"
EOF

# 重新加载 udev 规则
sudo udevadm control --reload-rules

# 触发规则生效
sudo udevadm trigger --subsystem-match=tty
```

**步骤 3：验证符号链接**

```bash
ls -la /dev/rs485_*
```

正常输出示例：

```
lrwxrwxrwx 1 root root 12 Feb  3 15:06 /dev/rs485_4 -> ttyCH9344USB0
lrwxrwxrwx 1 root root 12 Feb  3 15:06 /dev/rs485_5 -> ttyCH9344USB1
...
```

### 10.2 FT4232H 四路 RS485 模块

**步骤 1：确认设备识别**

```bash
# 查找 USB 设备
lsusb
# 应显示: Bus 001 Device 003: ID 0403:6011 Future Technology Devices International, Ltd FT4232H

# 查看内核日志
dmesg | grep -E "ttyUSB|ttyACM|serial"
# 应显示 ttyUSB10, ttyUSB11, ttyUSB12, ttyUSB13
```

**步骤 2：创建 udev 规则**

```bash
sudo tee /etc/udev/rules.d/99-rs485-ft4232h.rules << 'EOF'
# ============================================================
# FT4232H 四路 RS485 适配器
# 创建时间: 2026-01-23
# 说明: 将 FT4232H 的四个通道映射为固定的 rs485_X 设备名
# ============================================================

# 通道 A -> /dev/rs485_0
ACTION=="add", SUBSYSTEM=="tty", KERNEL=="ttyS*", \
    KERNELS=="1-1:1.0", \
    ATTRS{idVendor}=="0403", ATTRS{idProduct}=="6011", \
    SYMLINK+="rs485_0", MODE="0666", GROUP="dialout"

# 通道 B -> /dev/rs485_1
ACTION=="add", SUBSYSTEM=="tty", KERNEL=="ttyS*", \
    KERNELS=="1-1:1.1", \
    ATTRS{idVendor}=="0403", ATTRS{idProduct}=="6011", \
    SYMLINK+="rs485_1", MODE="0666", GROUP="dialout"

# 通道 C -> /dev/rs485_2
ACTION=="add", SUBSYSTEM=="tty", KERNEL=="ttyS*", \
    KERNELS=="1-1:1.2", \
    ATTRS{idVendor}=="0403", ATTRS{idProduct}=="6011", \
    SYMLINK+="rs485_2", MODE="0666", GROUP="dialout"

# 通道 D -> /dev/rs485_3
ACTION=="add", SUBSYSTEM=="tty", KERNEL=="ttyS*", \
    KERNELS=="1-1:1.3", \
    ATTRS{idVendor}=="0403", ATTRS{idProduct}=="6011", \
    SYMLINK+="rs485_3", MODE="0666", GROUP="dialout"
EOF

# 重新加载 udev 规则
sudo udevadm control --reload-rules
sudo udevadm trigger
```

**步骤 3：验证符号链接**

```bash
ls -la /dev/rs485_*
```

### 10.3 CH9112 四路 RS485 模块

**步骤 1：验证设备信息**

```bash
# 1. 查看 VID:PID
lsusb | grep -i ch

# 2. 查看详细接口编号
lsusb -v -d 1a86: 2>/dev/null | grep -E "idVendor|idProduct|bInterfaceNumber"

# 3. 查看实际设备节点
ls -la /dev/ttyUSB*

# 4. 查看每个设备的接口号（最重要！）
for dev in /dev/ttyUSB*; do
    echo "=== $dev ==="
    udevadm info --query=property --name=$dev | grep -E "ID_VENDOR_ID|ID_MODEL_ID|ID_USB_INTERFACE_NUM"
done
```

**步骤 2：创建 udev 规则**

根据步骤 1 获得的 `ID_USB_INTERFACE_NUM` 修改以下规则：

```bash
sudo tee /etc/udev/rules.d/99-ch9114-rs485.rules << 'EOF'
# CH9114 USB to 4x RS485
SUBSYSTEM=="tty", ATTRS{idVendor}=="1a86", ATTRS{idProduct}=="55e8", ENV{ID_USB_INTERFACE_NUM}=="00", SYMLINK+="rs485_0", MODE="0666"
SUBSYSTEM=="tty", ATTRS{idVendor}=="1a86", ATTRS{idProduct}=="55e8", ENV{ID_USB_INTERFACE_NUM}=="02", SYMLINK+="rs485_1", MODE="0666"
SUBSYSTEM=="tty", ATTRS{idVendor}=="1a86", ATTRS{idProduct}=="55e8", ENV{ID_USB_INTERFACE_NUM}=="04", SYMLINK+="rs485_2", MODE="0666"
SUBSYSTEM=="tty", ATTRS{idVendor}=="1a86", ATTRS{idProduct}=="55e8", ENV{ID_USB_INTERFACE_NUM}=="06", SYMLINK+="rs485_3", MODE="0666"
EOF

sudo udevadm control --reload-rules
sudo udevadm trigger
```

**步骤 3：验证**

```bash
ls -la /dev/rs485_*
```

---

## 第十一部分：USB 转以太网固定 IP 配置

### 11.1 临时配置固定 IP

适用于测试或临时使用场景：

```bash
sudo ip addr flush dev eth1
sudo ip addr add 192.168.1.100/24 dev eth1
sudo ip link set eth1 up
```

### 11.2 永久配置固定 IP（NetworkManager）

适用于 Ubuntu 24.04 的默认网络管理工具：

```bash
sudo nmcli con add type ethernet con-name "usb-eth1" ifname eth1
sudo nmcli con modify "usb-eth1" ipv4.addresses 192.168.11.100/24
sudo nmcli con modify "usb-eth1" ipv4.method manual
sudo nmcli con modify "usb-eth1" connection.autoconnect yes
sudo nmcli con up "usb-eth1"
```

**注意事项：**

USB 转以太网适配器的稳定性受硬件质量影响，部分廉价模块可能出现间歇性断连或 IP 地址丢失问题。

---

## 第十二部分：WCH 串口驱动安装

### 12.1 CH343 驱动（支持 CH9114）

**步骤 1：编译驱动**

```bash
# 进入驱动目录
cd ~/Desktop/ch343ser_linux-main/driver

# 编译
make

# 安装到内核模块目录
sudo make install
```

### 12.2 CH9344 驱动（支持 CH348）

**步骤 1：编译驱动**

```bash
# 进入驱动目录
cd ~/Desktop/LINUX/driver

# 编译
make

# 安装到内核模块目录
sudo make install
```

### 12.3 刷新模块依赖

```bash
sudo depmod -a
```

### 12.4 配置开机自动加载驱动

```bash
sudo tee /etc/modules-load.d/wch-serial.conf << 'EOF'
ch343
ch9344
EOF
```

**验证配置：**

```bash
cat /etc/modules-load.d/wch-serial.conf
```

### 12.5 CH9114 特殊处理（udev 规则）

CH9114 会被内核自带的 CDC-ACM 驱动抢占，需要通过 udev 规则强制解绑并绑定到正确的驱动。

**创建 udev 规则：**

```bash
sudo tee /etc/udev/rules.d/99-ch9114.rules << 'EOF'
# CH9114 (55e8) - 解绑CDC-ACM，绑定usb_ch343
ACTION=="add", SUBSYSTEM=="usb", ATTRS{idVendor}=="1a86", ATTRS{idProduct}=="55e8", \
        ATTR{bInterfaceNumber}=="00", \
        RUN+="/bin/sh -c 'echo %k > /sys/bus/usb/drivers/cdc_acm/unbind 2>/dev/null; echo %k > /sys/bus/usb/drivers/usb_ch343/bind 2>/dev/null'"

ACTION=="add", SUBSYSTEM=="usb", ATTRS{idVendor}=="1a86", ATTRS{idProduct}=="55e8", \
        ATTR{bInterfaceNumber}=="02", \
        RUN+="/bin/sh -c 'echo %k > /sys/bus/usb/drivers/cdc_acm/unbind 2>/dev/null; echo %k > /sys/bus/usb/drivers/usb_ch343/bind 2>/dev/null'"

ACTION=="add", SUBSYSTEM=="usb", ATTRS{idVendor}=="1a86", ATTRS{idProduct}=="55e8", \
        ATTR{bInterfaceNumber}=="04", \
        RUN+="/bin/sh -c 'echo %k > /sys/bus/usb/drivers/cdc_acm/unbind 2>/dev/null; echo %k > /sys/bus/usb/drivers/usb_ch343/bind 2>/dev/null'"

ACTION=="add", SUBSYSTEM=="usb", ATTRS{idVendor}=="1a86", ATTRS{idProduct}=="55e8", \
        ATTR{bInterfaceNumber}=="06", \
        RUN+="/bin/sh -c 'echo %k > /sys/bus/usb/drivers/cdc_acm/unbind 2>/dev/null; echo %k > /sys/bus/usb/drivers/usb_ch343/bind 2>/dev/null'"
EOF

# 重新加载规则
sudo udevadm control --reload-rules
```

**重启系统验证：**

```bash
sudo reboot
```

---

## 第十三部分：文件系统备份与克隆

### 13.1 板间文件系统备份（rsync）

**前置准备：**

- **主机（Ubuntu）**：安装 `openssh-client rsync`
- **板子（RK3399）**：安装 `openssh-server rsync`

```bash
# 主机端安装
sudo apt install openssh-client rsync

# 板子端安装
sudo apt install openssh-server rsync
```

**配置板子的 SSH 服务：**

编辑 SSH 配置文件：

```bash
sudo vi /etc/ssh/sshd_config
```

确保以下配置存在：

```
PermitRootLogin yes
```

保存退出（`:wq`）。

**重启 SSH 服务：**

```bash
sudo systemctl restart ssh
```

**检查 SSH 状态：**

```bash
sudo sshd -t
```

如果出现错误（如 `bad configuration option: eStrictModes`），说明配置文件有拼写错误，需要修正后重启。

**解决 "missing privilege separation" 警告：**

```bash
sudo mkdir -p /run/sshd
sudo chmod 0755 /run/sshd
sudo systemctl restart ssh
```

### 13.2 网络配置

**板子端固定 IP（临时）：**

```bash
sudo ip addr flush dev eth1
sudo ip addr add 192.168.20.190/24 dev eth1
sudo ip link set eth1 up
```

**主机端配置同网段 IP：**

在 Ubuntu 网络设置中，将主机的以太网接口配置为同一网段，例如：
- IP: `192.168.20.100`
- 子网掩码: `255.255.255.0`

### 13.3 执行备份

```bash
sudo rsync -avx root@192.168.20.190:/ ubuntu/
```

**参数说明：**

- `-a`：归档模式（保留权限、时间戳等）
- `-v`：详细输出
- `-x`：不跨越文件系统边界（避免备份 `/proc`、`/sys` 等虚拟文件系统）

**备份后目录结构：**

```
ubuntu/
├── bin/
├── boot/
├── dev/
├── etc/
├── home/
├── lib/
...
```

### 13.4 打包为固件镜像

备份完成后，使用脚本将文件夹打包为 ext4 镜像：

```bash
./mkext4.sh ubuntu ubuntu.img
```

**常见问题：**

**问题 1：找不到脚本**

- 检查脚本是否有执行权限：`chmod +x mkext4.sh`
- 确认脚本路径是否正确

**问题 2：权限不够**

使用 `sudo` 执行：

```bash
sudo ./mkext4.sh ubuntu ubuntu.img
```

**问题 3：Windows 换行符问题**

如果脚本从 Windows 复制过来，可能包含 CRLF 换行符，需要转换为 LF：

```bash
dos2unix mkext4.sh
```

或使用 sed：

```bash
sed -i 's/\r$//' mkext4.sh
```

### 13.5 替换 SDK 中的固件

将生成的 `ubuntu.img` 替换掉 SDK 中的原始文件：

```bash
cp ubuntu.img ~/SDK_PATH/ubuntu/ubuntu.img
```

然后执行整包打包：

```bash
cd ~/SDK_PATH
./build.sh all
```

---

## 第十四部分：GPIO 控制

### 14.1 设备树配置

**编辑设备树文件：**

```bash
vi kernel/arch/arm64/boot/dts/rockchip/rk3399/rd-rk3399.dts
```

**在 `rp_gpio` 驱动节点下添加新的 GPIO 控制节点：**

```bash
gpio4c5 {
    gpio_num = <&gpio4 RK_PC5 GPIO_ACTIVE_HIGH>;
    gpio_function = <0>;  // 0: output, 1: input
};
```

**参数说明：**

- `gpio_num`：引脚定义
  - `&gpio4`：GPIO Bank 4
  - `RK_PC5`：端口 C5（具体引脚需参考硬件原理图）
  - `GPIO_ACTIVE_HIGH`：高电平有效
- `gpio_function`：引脚功能
  - `0`：输出模式
  - `1`：输入模式

### 14.2 编译内核

只需编译内核即可生效：

```bash
./build.sh kernel
```

### 14.3 在板子上控制 GPIO

编译完成后，在板子的 `/proc/rp_gpio` 目录下会出现新创建的节点：

```bash
ls /proc/rp_gpio
# 输出: gpio4c5
```

**控制 GPIO 输出：**

```bash
# 输出高电平
echo 1 > /proc/rp_gpio/gpio4c5

# 输出低电平
echo 0 > /proc/rp_gpio/gpio4c5
```

**读取 GPIO 状态：**

```bash
cat /proc/rp_gpio/gpio4c5
```

---

## 附录：常见问题速查

### A. rsync 连接失败

**错误示例：**

```bash
ssh: connect to host 192.168.20.190 port 22: Connection refused
rsync: connection unexpectedly closed (0 bytes received so far) [Receiver]
rsync error: unexplained error (code 255) at io.c(232) [Receiver=3.2.7]
```

**解决方案：**

1. 检查板子的 SSH 服务是否启动：

```bash
sudo systemctl status ssh
```

2. 检查 SSH 配置是否正确：

```bash
sudo sshd -t
```

3. 如果配置无误，重启 SSH：

```bash
sudo systemctl restart ssh
```

4. 如果仍然失败，检查防火墙：

```bash
sudo ufw status
sudo ufw allow 22/tcp
```

### B. 内核编译时 DTS 语法错误

**调试命令：**

```bash
./build.sh kernel 2>&1 | tail -100
```

**常见错误类型：**

1. **引用不存在的节点**：检查 `&spi1`、`&gpio0` 等引用是否存在
2. **中断配置错误**：确认 `interrupt-parent` 和 `interrupts` 参数正确
3. **时钟配置错误**：确认 `clocks` 引用的时钟节点已定义

### C. MCP2515 初始化失败（Error 110）

**排查步骤：**

1. 检查晶振是否工作（8MHz）
2. 检查 SPI 引脚连接（MOSI、MISO、SCLK、CS）
3. 检查中断引脚连接（INT）
4. **重点检查电平转换芯片**（如 TXS0108E）

**手动触发驱动绑定：**

```bash
echo "spi0.0" | sudo tee /sys/bus/spi/drivers/mcp251x/bind
```

观察 `dmesg | grep -i mcp` 输出。



---

## 杂项
为了完善该sop
有一些特别的问题记录在此，仅是调试中碰到的问题，借此参考

### 1.文件系统备份问题
在备份开始的时候不止加200mb，需要加到15%以上要不会出错

cp: error writing '/tmp_ext2/var/log/journal/0f263d1ebd4f48cabf7e655945dde93a/user-1000@e153f7c3900140a0ac0d94b23cc124b5-00000000000c9044-000649fec819c959.journal': No space left on device
cp: cannot create regular file '/tmp_ext2/var/log/journal/0f263d1ebd4f48cabf7e655945dde93a/user-1000@e153f7c3900140a0ac0d94b23cc124b5-00000000000d907c-000649ffe633ee99.journal': No space left on device
cp: error writing '/tmp_ext2/var/log/journal/0f263d1ebd4f48cabf7e655945dde93a/user-1000@e153f7c3900140a0ac0d94b23cc124b5-00000000000e90d4-00064a01044e4fb0.journal': No space left on device
cp: cannot create regular file 
运行指令其中13000为mb
sudo ./mkext4.sh rootfs.ext4 13000 ubuntu/

有的时候会出现速度非常快的情况，有可能是sync自动查询修改部分，但是第一次很快一定有问题会导致烧写的时候速度很快，但是根本没变化

把文件系统当成磁盘挂载，看到10796和du -sm一致大概大概可以判断成功
alley@alley-HP-ubuntu:~/Desktop/ubuntu_make$ sudo mount -o loop rootfs.ext4 /mnt/test
alley@alley-HP-ubuntu:~/Desktop/ubuntu_make$ sudo du -sm /mnt/test
10796    /mnt/test
alley@alley-HP-ubuntu:~/Desktop/ubuntu_make$ ls /mnt/test
bin                lib.usr-is-merged  root                      sys
bin.usr-is-merged  lost+found         rpcorestress-result.html  system
boot               media              rp_test                   tmp
dev                mnt                run                       userdata
etc                opt                sbin                      usr
home               proc               sbin.usr-is-merged        var
lib                rockchip-test      srv                       vendor
alley@alley-HP-ubuntu:~/Desktop/ubuntu_make$ sudo umount /mnt/test
alley@alley-HP-ubuntu:~/Desktop/ubuntu_make$


### 2.设备树修改问题

主要就修改两个点从设备的挂载，主要看驱动compatible，中断接在哪个脚interrupts = <RK_PB0 IRQ_TYPE_LEVEL_LOW>;，对应的晶振是多少

对gpio的设置，只要看在rp——gpio的驱动下添加引脚固定名字就行了

### 3. WLAN 模块消失

**原因：**

- 进入 Loader 模式后非正常退出
- 只烧写 Boot 分区而非完整固件

**解决方案：**

1. 重新进入 Loader 模式，正常拔插
2. 使用完整固件烧写（而非分区烧写）
3. 使用固件升级功能更新系统

解决方案偶尔有效，如果还是不行只能整包打包烧写，但是好像新底板的wifi模块不如旧的稳定？
