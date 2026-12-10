#include "serial_win32.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <setupapi.h>
#include <devguid.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <regex>

namespace vna {

namespace {

std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
    return out;
}

std::string toUpper(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string queryDeviceProperty(HDEVINFO devInfo, SP_DEVINFO_DATA* devData, DWORD prop) {
    DWORD regType = 0;
    DWORD sizeBytes = 0;
    SetupDiGetDeviceRegistryPropertyW(devInfo, devData, prop, &regType, nullptr, 0, &sizeBytes);
    if (sizeBytes == 0) {
        return {};
    }
    std::wstring buf(sizeBytes / sizeof(wchar_t) + 1, L'\0');
    if (!SetupDiGetDeviceRegistryPropertyW(
            devInfo,
            devData,
            prop,
            &regType,
            reinterpret_cast<PBYTE>(buf.data()),
            static_cast<DWORD>(buf.size() * sizeof(wchar_t)),
            nullptr)) {
        return {};
    }
    // Trim trailing NULs
    while (!buf.empty() && buf.back() == L'\0') {
        buf.pop_back();
    }
    return wideToUtf8(buf);
}

std::string formatWin32Error(DWORD code) {
    wchar_t* msg = nullptr;
    DWORD len = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr,
        code,
        0,
        reinterpret_cast<LPWSTR>(&msg),
        0,
        nullptr);
    std::string result = "Win32 error " + std::to_string(code);
    if (len > 0 && msg != nullptr) {
        std::wstring w(msg, len);
        while (!w.empty() && (w.back() == L'\r' || w.back() == L'\n')) {
            w.pop_back();
        }
        result += ": " + wideToUtf8(w);
    }
    if (msg != nullptr) {
        LocalFree(msg);
    }
    return result;
}

}  // namespace

std::vector<ComPortInfo> enumerateComPorts() {
    std::vector<ComPortInfo> ports;
    HDEVINFO devInfo = SetupDiGetClassDevsW(&GUID_DEVCLASS_PORTS, nullptr, nullptr, DIGCF_PRESENT);
    if (devInfo == INVALID_HANDLE_VALUE) {
        return ports;
    }

    std::regex comRegex(R"(\((COM\d+)\))", std::regex_constants::icase);
    SP_DEVINFO_DATA devData{};
    devData.cbSize = sizeof(SP_DEVINFO_DATA);

    for (DWORD i = 0; SetupDiEnumDeviceInfo(devInfo, i, &devData); ++i) {
        std::string friendly = queryDeviceProperty(devInfo, &devData, SPDRP_FRIENDLYNAME);
        std::string hwid = queryDeviceProperty(devInfo, &devData, SPDRP_HARDWAREID);

        std::string portName;
        HKEY hKey = SetupDiOpenDevRegKey(devInfo, &devData, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
        if (hKey != INVALID_HANDLE_VALUE) {
            wchar_t valBuf[64]{};
            DWORD valSize = sizeof(valBuf);
            DWORD valType = 0;
            if (RegQueryValueExW(hKey, L"PortName", nullptr, &valType, reinterpret_cast<LPBYTE>(valBuf), &valSize) == ERROR_SUCCESS) {
                portName = wideToUtf8(valBuf);
            }
            RegCloseKey(hKey);
        }

        if (portName.empty()) {
            std::smatch m;
            if (std::regex_search(friendly, m, comRegex)) {
                portName = m[1].str();
            }
        }

        if (portName.rfind("COM", 0) == 0 || portName.rfind("com", 0) == 0) {
            ComPortInfo info;
            info.portName = toUpper(portName);
            info.friendlyName = friendly.empty() ? info.portName : friendly;
            info.hardwareId = hwid;
            std::string upHw = toUpper(hwid);
            info.isNanoVnaV2 = (upHw.find("VID_04B4") != std::string::npos &&
                                upHw.find("PID_0008") != std::string::npos);
            info.isNanoVnaH = (upHw.find("VID_0483") != std::string::npos &&
                               upHw.find("PID_5740") != std::string::npos);
            ports.push_back(std::move(info));
        }
    }

    SetupDiDestroyDeviceInfoList(devInfo);

    std::sort(ports.begin(), ports.end(), [](const ComPortInfo& a, const ComPortInfo& b) {
        if (a.isKnownNanoVna() != b.isKnownNanoVna()) {
            return a.isKnownNanoVna() > b.isKnownNanoVna();
        }
        if (a.isNanoVnaV2 != b.isNanoVnaV2) {
            return a.isNanoVnaV2 > b.isNanoVnaV2;
        }
        int na = (a.portName.size() > 3) ? std::atoi(a.portName.c_str() + 3) : 0;
        int nb = (b.portName.size() > 3) ? std::atoi(b.portName.c_str() + 3) : 0;
        return na < nb;
    });
    return ports;
}

SerialPort::~SerialPort() {
    close();
}

bool SerialPort::open(const std::string& portName, uint32_t baudRate, std::string& err) {
    close();
    std::string devPath = (portName.rfind("\\\\.\\", 0) == 0) ? portName : ("\\\\.\\" + portName);
    std::wstring wpath = utf8ToWide(devPath);

    HANDLE h = CreateFileW(
        wpath.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        err = formatWin32Error(GetLastError());
        return false;
    }

    SetupComm(h, 16384, 16384);

    DCB dcb{};
    dcb.DCBlength = sizeof(DCB);
    if (!GetCommState(h, &dcb)) {
        err = formatWin32Error(GetLastError());
        CloseHandle(h);
        return false;
    }

    dcb.BaudRate = baudRate;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fParity = FALSE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;

    if (!SetCommState(h, &dcb)) {
        err = formatWin32Error(GetLastError());
        CloseHandle(h);
        return false;
    }

    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = 10;
    timeouts.ReadTotalTimeoutMultiplier = 0;
    timeouts.ReadTotalTimeoutConstant = 50;
    timeouts.WriteTotalTimeoutMultiplier = 0;
    timeouts.WriteTotalTimeoutConstant = 1000;
    if (!SetCommTimeouts(h, &timeouts)) {
        err = formatWin32Error(GetLastError());
        CloseHandle(h);
        return false;
    }

    PurgeComm(h, PURGE_RXCLEAR | PURGE_TXCLEAR);
    handle_ = h;
    return true;
}

void SerialPort::close() {
    if (handle_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(handle_));
        handle_ = nullptr;
    }
}

void SerialPort::flushInput() {
    if (handle_ != nullptr) {
        PurgeComm(static_cast<HANDLE>(handle_), PURGE_RXCLEAR);
    }
}

bool SerialPort::writeAll(const uint8_t* data, size_t len, std::string& err) {
    if (handle_ == nullptr) {
        err = "Serial port is not open.";
        return false;
    }
    HANDLE h = static_cast<HANDLE>(handle_);
    size_t sent = 0;
    while (sent < len) {
        DWORD written = 0;
        if (!WriteFile(h, data + sent, static_cast<DWORD>(len - sent), &written, nullptr)) {
            err = formatWin32Error(GetLastError());
            return false;
        }
        if (written == 0) {
            err = "Serial write timed out.";
            return false;
        }
        sent += written;
    }
    return true;
}

size_t SerialPort::readExact(
    uint8_t* out,
    size_t len,
    uint32_t timeoutMs,
    const std::atomic<bool>* cancelFlag) {
    if (handle_ == nullptr || len == 0) {
        return 0;
    }
    HANDLE h = static_cast<HANDLE>(handle_);
    size_t received = 0;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);

    while (received < len) {
        if (cancelFlag != nullptr && cancelFlag->load()) {
            break;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            break;
        }
        DWORD bytesRead = 0;
        if (!ReadFile(h, out + received, static_cast<DWORD>(len - received), &bytesRead, nullptr)) {
            break;
        }
        received += bytesRead;
    }
    return received;
}

bool SerialPort::readUntil(
    std::string& out,
    const std::string& marker,
    uint32_t timeoutMs,
    const std::atomic<bool>* cancelFlag) {
    if (handle_ == nullptr || marker.empty()) {
        return false;
    }
    if (out.find(marker) != std::string::npos) {
        return true;
    }

    HANDLE h = static_cast<HANDLE>(handle_);
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    char buf[1024];

    while (std::chrono::steady_clock::now() < deadline) {
        if (cancelFlag != nullptr && cancelFlag->load()) {
            return false;
        }
        DWORD bytesRead = 0;
        if (!ReadFile(h, buf, sizeof(buf), &bytesRead, nullptr)) {
            return false;
        }
        if (bytesRead > 0) {
            out.append(buf, bytesRead);
            if (out.find(marker) != std::string::npos) {
                return true;
            }
        }
    }
    return out.find(marker) != std::string::npos;
}

}  // namespace vna
