#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace vna {

struct ComPortInfo {
    std::string portName;      // e.g. "COM7"
    std::string friendlyName;  // e.g. "USB シリアル デバイス (COM7)"
    std::string hardwareId;    // e.g. "USB\\VID_04B4&PID_0008..."
    bool isNanoVnaV2 = false;
    bool isNanoVnaH = false;

    bool isKnownNanoVna() const { return isNanoVnaV2 || isNanoVnaH; }
};

std::vector<ComPortInfo> enumerateComPorts();

class SerialPort {
public:
    SerialPort() = default;
    ~SerialPort();

    SerialPort(const SerialPort&) = delete;
    SerialPort& operator=(const SerialPort&) = delete;

    bool open(const std::string& portName, uint32_t baudRate, std::string& err);
    void close();
    bool isOpen() const { return handle_ != nullptr; }

    void flushInput();
    bool writeAll(const uint8_t* data, size_t len, std::string& err);
    size_t readExact(
        uint8_t* out,
        size_t len,
        uint32_t timeoutMs,
        const std::atomic<bool>* cancelFlag = nullptr);
    bool readUntil(
        std::string& out,
        const std::string& marker,
        uint32_t timeoutMs,
        const std::atomic<bool>* cancelFlag = nullptr);

private:
    void* handle_ = nullptr;  // Win32 HANDLE
};

}  // namespace vna
