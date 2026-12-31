#pragma once

#include <windows.h>

#include <atomic>
#include <functional>
#include <string>
#include <thread>

class SerialReceiver
{
public:
    using Message = std::function<void(const std::string&)>;
    SerialReceiver() = default;
    ~SerialReceiver();
    SerialReceiver(const SerialReceiver&) = delete;
    SerialReceiver& operator=(const SerialReceiver&) = delete;
    bool Open(const std::wstring& name, unsigned baud, Message line, Message warning,
              Message error, std::wstring& failure);
    void Close();
    bool IsOpen() const { return port_ != INVALID_HANDLE_VALUE; }

private:
    HANDLE port_ = INVALID_HANDLE_VALUE;
    std::atomic<bool> stopping_{false};
    std::thread reader_;
};

std::wstring WindowsError(DWORD error);
