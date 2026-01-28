

## 一、原本pdf（rk3399-linux使用指导文档-20230321.pdf）给的

本文档解决在 Ubuntu 24.04 上搭建 RK3399 SDK 编译环境时遇到的包兼容性问题。由于 Ubuntu 24.04 相比早期版本移除了大量过时的包，原始的依赖安装命令无法直接使用。
以及后续spi2can的mcp2515芯片驱动问题与应用层问题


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

---

## 二、不可用的


- **python-linaro-image-tools / linaro-image-tools**: **直接跳过，不安装**。
- **libncurses5**: 使用 `libncurses-dev` 替代
- **libqt4-dev**: 使用 `qtbase5-dev` 替代
- **python-matplotlib**: 使用 `python3-matplotlib` 替代

---

## 三、需要替换的包

| 原始包名 | Ubuntu 24.04 替代包 | 说明 |
|----------|---------------------|------|
| `python` | `python-is-python3` | 创建 `/usr/bin/python` → `python3` 的符号链接 |
| `libncurses5` | `libncurses-dev` | ncurses6 开发库 |
| `libncurses5-dev` | `libncurses-dev` | apt 会自动选择正确版本 |
| `libqt4-dev` | `qtbase5-dev` | Qt5 开发库 |
| `python-matplotlib` | `python3-matplotlib` | Python 3 版本 |
| `git-core` | `git` | apt 会自动映射 |

---

## 四、gcc-multilib 冲突问题


| 包名 | 用途 |
|------|------|
| `gcc-multilib` | 让 x86_64 GCC 能编译 32 位 x86 程序（`-m32` 选项） |
| `gcc-aarch64-linux-gnu` | ARM64 交叉编译器，用于编译 RK3399 的内核、u-boot 等 |
| `gcc-arm-linux-gnueabihf` | ARM32 交叉编译器，用于编译 32 位 ARM 程序 |

这三者在 Ubuntu 24.04 的 GCC 13 上存在包级别的冲突，**无法同时安装**。

### 解决方案

**放弃 `gcc-multilib` 和 `g++-multilib`，优先保留 ARM 交叉编译器。**


**实测结论**:还没发现问题不懂后续会不会有问题

## 五、额外需要安装的包

- **lz4**
- **libgmp-dev**
- **libmpc-dev**
- **libmpfr-dev**



## 六、安装命令

### 步骤 1：启用 32 位架构支持

```bash
sudo dpkg --add-architecture i386
sudo apt update
```

### 步骤 2：安装所有依赖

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

### 步骤 3：验证关键工具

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

## 七、常见错误
### 1：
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
### 解决方案

**kernal常见原因就是改动dts的时候出现错误，建议不要修改替换直接在里面修改**
**想知道具体问题是在哪里可以运行**
```bash
 ./build.sh kernel 2>&1 | tail -100
```
找到类似于Reference to non -extistent node or Label"sPi1nO csO"这样的问题，需要查对应芯片的中间文件
后续修改就可以了
### 注意
还需要检查interrupt-parent 对应哪个脚
### 奇怪问题
### 1：进入loader模式后不烧写出现奇怪问题WLAN不见了差ifconfig -a，直接找不到WLAN0
因为loader模式没烧直接拔插导致没回到默认情况导致的再进入loader模式一下拔插就行了,但是wifi出现的是好是坏，应该只能全局编译之后使用固件升级。
### 2：mcp驱动似乎已经完善了但是无法和mcp2515芯片通讯
问题出在mcp2515回复了但是被电平转换芯片吞了没有给出来，要怎么去确定是哪里的问题就很麻烦，首先先查
```bash
ifconfig -a
```
如果ok的话会出现can0的网口，
```bash
can0: flags=128<NOARP>  mtu 16
        unspec 00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00  txqueuelen 10  (UNSPEC)
        RX packets 0  bytes 0 (0.0 B)
        RX errors 0  dropped 0  overruns 0  frame 0
        TX packets 0  bytes 0 (0.0 B)
        TX errors 0  dropped 0 overruns 0  carrier 0  collisions 0
```
但是没有的话就要考虑有几个问题，可能性首先1.芯片问题2.内核没有驱动，设备树修改错误。
具体流程应该就是先修改makefile，把mcp251x注册进要编进内核的东西里面，厂家似乎已经添加好了，要找的话就可以在日志里去找
```bash
dmesg | grep -i mcp
```

```bash
rpdzkj@ubuntu2404:~/bluetooth$ dmesg | grep -i mcp
[    4.956751] mcp251x spi0.0 can0: MCP2515 successfully initialized.
```
如果出现error110常见问题为芯片通讯问题，查看电平转换或者mcp2515.
如果查看日志没有看到mcp succeed 还需要修改设备树
设备树需要改两个地方1.晶振2.从设备
```bash
	osc_8m: osc8m {
		compatible = "fixed-clock";
		#clock-cells = <0>;
		clock-frequency = <8000000>;
};
```
```bash
&spi1 {
        status = "okay";
        /* rewrite pinctrl, for cs1 used to be gpio */
        pinctrl-names ="default";
        pinctrl-0 =<&spi1_clk &spi1_tx &spi1_rx &spi1_cs0>;
        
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
在设备中打开了spi改为okay，就有了devices和drivers，之后会进行匹配成功了就能，怎么知道匹配成功应该是spi给mcp2515问讯他回复了，收到合格之后才能证明说通讯正常
之前的问题出在确实能找到驱动且出现了error为110，是超时
```bash
rpdzkj@ubuntu2404:~$ dmesg | grep -i mcp
[    6.748987] mcp251x spi0.0: MCP251x didn't enter in conf mode after reset
[    6.749063] mcp251x spi0.0: Probe failed, err=110
[    6.749105] mcp251x: probe of spi0.0 failed with error -110
```
一直考虑为芯片出现问题，就测试1.tx口是否能正常发送东西--正常2.是否有回复--没有。考虑芯片损坏没有回复。如何查看
```bash
echo "spi0.0" | sudo tee /sys/bus/spi/drivers/mcp251x/bind
```
手动触发重连，发现芯片返回了信息但是从电平芯片出来后没了，所以问题出现在电平芯片。

最后成功状态为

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
即为成功
### 3：找不到wlan0模块
要整版烧写不能只部分烧写，分区烧写boot会出现wlan起不来的情况，具体原因不懂，但是偶尔进入loader之后直接拔插会好，所以建议直接整包编译

## 八、c环境
1.先安装gcc编译器
没有安装的话没有编译器，要自己下载

### 1. 解锁所有被固定的包 + 强制更新源

```bash
sudo apt-mark unhold $(dpkg --get-selections | grep hold | awk '{print $1}')
```
```bash
sudo apt update --fix-missing
```
### 2. 强制安装核心依赖包（解决 gcc-14-base 缺失）
```bash
sudo apt install -y gcc-14-base=14.2.0-4ubuntu2~24.04 --force-yes
```
### 3. 修复所有损坏的依赖（关键：自动拉取匹配版本的核心库）
```bash
sudo apt --fix-broken install -y
```
### 4. 重新安装基础编译器套件
```bash
sudo apt install -y build-essential gcc g++
```
### 5. build-essential没有安装头文件
```bash
ls -la /usr/include/sys/socket.h
# 结果：socket.h 不存在
```
要下载
```bash
sudo apt install libc6-dev -y
```
.有可能会失败，再运行
```bash
sudo apt install --reinstall libc6-dev -y
```
### 6. 蓝牙依赖
```bash
sudo apt-get update
sudo apt-get install libbluetooth-dev libglib2.0-dev pkg-config
```
### 对于spi转can的程序环境配置结束，基本没有什么问题，使用的库都为linux官方库。
### 使用代码为spi2can2.c
### 奇怪问题
h文件不在常规的/usr/include/sys/下。可能是定制系统，实际路径在/usr/include/aarch64-linux-gnu/sys/。


## 九、如何使用spi2can

can分析仪文件在机制科技下CAN分析仪资料20250618里面

首先先看一下打开了没有
```bash
rpdzkj@ubuntu2404:~$ ifconfig -a
can0: flags=128<NOARP>  mtu 16
        unspec 00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00  txqueuelen 10  (UNSPEC)
        RX packets 0  bytes 0 (0.0 B)
        RX errors 0  dropped 0  overruns 0  frame 0
        TX packets 0  bytes 0 (0.0 B)
        TX errors 0  dropped 0 overruns 0  carrier 0  collisions 0
```
### 1.先关闭
```bash
ip link set can0 down
```
### 2.设置波特率
```bash
ip link set can0 type can bitrate 250000
```
### 3.再打开

```bash
ip link set can0 up
```
### 使用canpro软件可以查看收发能力
### 1.使用指令接收
```bash
sudo ./spi2can/spi2can2 can0 recv -l
```
![](docs/recv.png)
### 2.使用指令发送
```bash
sudo ./spi2can/spi2can2 can0 send 123#aabbccdd
```
![](docs/send.png)

### 3.接收后写入txt文件

```bash
sudo ./spi2can/spi2can2 can0 recv -l -f ~/spi2can/test.txt
```

![](docs/recv_f.png)
![](docs/txt.png)

## 十、如何使用ble收发

### 1.主机电脑需要配置驱动并配置串口调试助手

```bash
CP210x_VCP_Windows
```
### 2.主机配置
主机需要配置 1.查看是否工作正常发送AT,得到回复OK 2.使用AT+SCAN扫描得到地址，可以找到rk3399字样 3.使用AT+CON<地址>连接 4.配置主机服务号，发送特征值 5.可以进行发送测试

打开板端可执行文件，给权限就能使用
![](docs/connect.png)

![](docs/COM.png)

##十一、如何使用windows端.net界面操作

既然已经配置好了服务号和通道为FFE0和FFE1，那直接就可以在master端直接写死成FFE0和FFE1，然后使用mac连接上ble，就可以直接操作ble了。
![](docs/scan.png)
扫描
![](docs/peizhi.png)
一键配置服务号和通道
![](docs/m2s.png)
主机发送
![](docs/s2m.png)
从机发送









## 杂项


### 1.如何使用vnc，需要下载x11

第 1 步：安装 x11vnc
```bash
sudo apt update
sudo apt install x11vnc -y
```

第 2 步：设置 VNC 密码
```bash
# 创建密码文件目录
mkdir -p ~/.vnc

x11vnc -storepasswd
```
第 3 步：测试启动 VNC
```bash

x11vnc -display :0 -auth /var/run/slim.auth -forever -rfbauth ~/.vnc/passwd -rfbport 5900 -shared
```

### 2.固定FT4232H四路转485模块的问题


```bash
# 查找 ttyUSB 设备 - 无结果
ls -la /dev/ttyUSB* /dev/ttyACM* 2>/dev/null
# (无输出)

# 查看 USB 设备 - 已识别
lsusb
# Bus 001 Device 003: ID 0403:6011 Future Technology Devices International, Ltd FT4232H

# 查看内核日志 - 显示已挂载
dmesg | grep -E "ttyUSB|ttyACM|serial"
# [63911.609545] usb 1-1: FTDI USB Serial Device converter now attached to ttyUSB10
# [63911.613406] usb 1-1: FTDI USB Serial Device converter now attached to ttyUSB11
# [63911.617573] usb 1-1: FTDI USB Serial Device converter now attached to ttyUSB12
# [63911.621425] usb 1-1: FTDI USB Serial Device converter now attached to ttyUSB13
```

创建符号链接
```bash
# 创建 udev 规则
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
验证符号链接

```bash
ls -la /dev/rs485_*
```

对于ch9112
```bash
可能需要先验证信息
# 1. 查看 VID:PID 是否匹配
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

得到的参数需要对应修改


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

# 验证
ls -la /dev/rs485_*
```
