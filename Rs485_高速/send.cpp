/*
 * RS485 从设备模拟器 - Windows C++
 * 功能: 接收93字节帧，回复120字节
 * 编译: g++ -O2 -o rs485_slave.exe rs485_slave.cpp
 * 或使用 Visual Studio
 */

#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

 // ============================================================================
 // 配置
 // ============================================================================
#define BAUDRATE        1000000
#define RX_FRAME_SIZE   93
#define TX_SIZE         120

// 帧头
static const uint8_t FRAME_HEADER[] = { 0x00, 0x10, 0x00, 0x30, 0x00, 0x2A, 0x54 };
#define HEADER_SIZE     7

// ============================================================================
// 全局变量
// ============================================================================
static HANDLE g_hSerial = INVALID_HANDLE_VALUE;
static volatile bool g_running = true;

// 固定回复数据 (120 字节 0xAA)
static uint8_t g_response[TX_SIZE];

// ============================================================================
// 打开串口
// ============================================================================
HANDLE OpenSerialPort(const char* portName, int baudrate) {
    char fullName[32];
    snprintf(fullName, sizeof(fullName), "\\\\.\\%s", portName);

    HANDLE hSerial = CreateFileA(
        fullName,
        GENERIC_READ | GENERIC_WRITE,
        0,
        NULL,
        OPEN_EXISTING,
        0,
        NULL
    );

    if (hSerial == INVALID_HANDLE_VALUE) {
        printf("错误: 无法打开 %s (错误码: %lu)\n", portName, GetLastError());
        return INVALID_HANDLE_VALUE;
    }

    // 配置串口参数
    DCB dcb = { 0 };
    dcb.DCBlength = sizeof(DCB);

    if (!GetCommState(hSerial, &dcb)) {
        printf("错误: GetCommState 失败\n");
        CloseHandle(hSerial);
        return INVALID_HANDLE_VALUE;
    }

    dcb.BaudRate = baudrate;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fParity = FALSE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl = DTR_CONTROL_DISABLE;
    dcb.fRtsControl = RTS_CONTROL_DISABLE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;

    if (!SetCommState(hSerial, &dcb)) {
        printf("错误: SetCommState 失败\n");
        CloseHandle(hSerial);
        return INVALID_HANDLE_VALUE;
    }

    // 设置超时
    COMMTIMEOUTS timeouts = { 0 };
    timeouts.ReadIntervalTimeout = 5;           // 字符间超时 5ms
    timeouts.ReadTotalTimeoutMultiplier = 0;
    timeouts.ReadTotalTimeoutConstant = 10;     // 总超时 10ms
    timeouts.WriteTotalTimeoutMultiplier = 0;
    timeouts.WriteTotalTimeoutConstant = 100;

    if (!SetCommTimeouts(hSerial, &timeouts)) {
        printf("错误: SetCommTimeouts 失败\n");
        CloseHandle(hSerial);
        return INVALID_HANDLE_VALUE;
    }

    // 设置缓冲区大小
    SetupComm(hSerial, 65536, 65536);

    // 清空缓冲区
    PurgeComm(hSerial, PURGE_RXCLEAR | PURGE_TXCLEAR);

    return hSerial;
}

// ============================================================================
// 发送数据
// ============================================================================
bool SerialWrite(HANDLE hSerial, const uint8_t* data, int len) {
    DWORD written = 0;
    if (!WriteFile(hSerial, data, len, &written, NULL)) {
        printf("错误: 写入失败\n");
        return false;
    }
    FlushFileBuffers(hSerial);
    return (int)written == len;
}

// ============================================================================
// 读取数据
// ============================================================================
int SerialRead(HANDLE hSerial, uint8_t* buf, int maxLen) {
    DWORD bytesRead = 0;
    if (!ReadFile(hSerial, buf, maxLen, &bytesRead, NULL)) {
        return -1;
    }
    return (int)bytesRead;
}

// ============================================================================
// 检查是否全是噪声
// ============================================================================
bool IsNoise(const uint8_t* data, int len) {
    for (int i = 0; i < len; i++) {
        if (data[i] != 0xFF && data[i] != 0xFE && data[i] != 0xFD) {
            return false;
        }
    }
    return true;
}

// ============================================================================
// 在缓冲区中查找帧头
// ============================================================================
int FindHeader(const uint8_t* buf, int len) {
    for (int i = 0; i <= len - HEADER_SIZE; i++) {
        if (memcmp(buf + i, FRAME_HEADER, HEADER_SIZE) == 0) {
            return i;
        }
    }
    return -1;
}

// ============================================================================
// 打印十六进制
// ============================================================================
void PrintHex(const uint8_t* data, int len, int maxShow) {
    int show = (len > maxShow) ? maxShow : len;
    for (int i = 0; i < show; i++) {
        printf("%02X ", data[i]);
    }
    if (len > maxShow) {
        printf("...");
    }
}

// ============================================================================
// 控制台 Ctrl+C 处理
// ============================================================================
BOOL WINAPI ConsoleHandler(DWORD signal) {
    if (signal == CTRL_C_EVENT || signal == CTRL_BREAK_EVENT) {
        g_running = false;
        return TRUE;
    }
    return FALSE;
}

// ============================================================================
// 主函数
// ============================================================================
int main(int argc, char* argv[]) {
    if (argc < 2) {
        printf("RS485 从设备模拟器 (Windows C++)\n");
        printf("================================\n");
        printf("用法: %s <COM端口>\n", argv[0]);
        printf("示例: %s COM12\n", argv[0]);
        return 1;
    }

    const char* portName = argv[1];

    // 设置 Ctrl+C 处理
    SetConsoleCtrlHandler(ConsoleHandler, TRUE);

    // 初始化回复数据
    memset(g_response, 0xAA, TX_SIZE);

    // 打开串口
    g_hSerial = OpenSerialPort(portName, BAUDRATE);
    if (g_hSerial == INVALID_HANDLE_VALUE) {
        return 1;
    }

    printf("✓ 串口 %s 已打开, 波特率 %d\n", portName, BAUDRATE);
    printf("============================================================\n");
    printf("等待 Linux 发送数据... (Ctrl+C 停止)\n");
    printf("============================================================\n\n");

    // 接收缓冲区
    uint8_t rxBuf[4096];
    int rxLen = 0;

    uint32_t validCount = 0;
    uint32_t noiseCount = 0;

    uint8_t tempBuf[256];

    while (g_running) {
        // 读取数据
        int n = SerialRead(g_hSerial, tempBuf, sizeof(tempBuf));

        if (n > 0) {
            // 添加到缓冲区
            if (rxLen + n < (int)sizeof(rxBuf)) {
                memcpy(rxBuf + rxLen, tempBuf, n);
                rxLen += n;
            }
            else {
                // 缓冲区溢出，清空
                printf("  [警告] 缓冲区溢出，清空\n");
                rxLen = 0;
            }
            continue;  // 继续读取
        }

        // 没有新数据，处理缓冲区
        if (rxLen > 0) {
            // 等待 5ms 确认没有更多数据
            Sleep(5);

            n = SerialRead(g_hSerial, tempBuf, sizeof(tempBuf));
            if (n > 0) {
                if (rxLen + n < (int)sizeof(rxBuf)) {
                    memcpy(rxBuf + rxLen, tempBuf, n);
                    rxLen += n;
                }
                continue;
            }

            // ========== 处理接收到的数据 ==========

            // 检查是否全是噪声
            if (IsNoise(rxBuf, rxLen)) {
                noiseCount++;
                if (noiseCount % 100 == 1) {
                    printf("  [噪声] 已过滤 %u 次\n", noiseCount);
                }
                rxLen = 0;
                continue;
            }

            // 查找帧头
            int pos = FindHeader(rxBuf, rxLen);

            if (pos == -1) {
                // 没有帧头，丢弃
                printf("  [丢弃] %d 字节无效数据: ", rxLen);
                PrintHex(rxBuf, rxLen, 16);
                printf("\n");
                rxLen = 0;
                continue;
            }

            // 跳过帧头前的数据
            if (pos > 0) {
                printf("  [跳过] 帧头前 %d 字节\n", pos);
                memmove(rxBuf, rxBuf + pos, rxLen - pos);
                rxLen -= pos;
            }

            // 检查长度
            if (rxLen < RX_FRAME_SIZE) {
                printf("  [不完整] 只有 %d 字节，需要 %d\n", rxLen, RX_FRAME_SIZE);
                rxLen = 0;
                continue;
            }

            // ========== 有效帧 ==========
            validCount++;
            uint8_t pattern = rxBuf[9];

            // 获取时间
            SYSTEMTIME st;
            GetLocalTime(&st);

            printf("[%02d:%02d:%02d.%03d] #%04u 有效帧 模式:0x%02X 数据:",
                st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                validCount, pattern);
            PrintHex(rxBuf, 12, 12);
            printf("...\n");

            // 移除已处理的帧
            if (rxLen > RX_FRAME_SIZE) {
                memmove(rxBuf, rxBuf + RX_FRAME_SIZE, rxLen - RX_FRAME_SIZE);
                rxLen -= RX_FRAME_SIZE;
            }
            else {
                rxLen = 0;
            }

            // 发送回复
            if (SerialWrite(g_hSerial, g_response, TX_SIZE)) {
                printf("              → 回复 %d 字节\n", TX_SIZE);
            }
            else {
                printf("              → 发送失败!\n");
            }
        }
        else {
            // 空闲
            Sleep(1);
        }
    }

    printf("\n============================================================\n");
    printf("统计:\n");
    printf("  有效帧: %u\n", validCount);
    printf("  过滤噪声: %u\n", noiseCount);
    printf("============================================================\n");

    CloseHandle(g_hSerial);
    return 0;
}