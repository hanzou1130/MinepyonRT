#include "SerialReceiver.h"
#include "ProfilerProtocol.h"

#include <string>
#include <system_error>
#include <utility>

std::wstring WindowsError(DWORD error)
{
    wchar_t* buffer = nullptr;
    DWORD length = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM
        | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, error, 0,
        reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    std::wstring message = length != 0 ? std::wstring(buffer, length) : L"Unknown Windows error";
    if (buffer != nullptr)
    {
        LocalFree(buffer);
    }
    while (!message.empty() && (message.back() == L'\r' || message.back() == L'\n'))
    {
        message.pop_back();
    }
    return message + L" (error " + std::to_wstring(error) + L")";
}

SerialReceiver::~SerialReceiver()
{
    Close();
}

bool SerialReceiver::Open(const std::wstring& name, unsigned baud, Message line,
                          Message warning, Message error, std::wstring& failure)
{
    if (IsOpen())
    {
        failure = L"Serial port is already open.";
        return false;
    }
    const std::wstring path = L"\\\\.\\" + name;
    HANDLE port = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (port == INVALID_HANDLE_VALUE)
    {
        failure = WindowsError(GetLastError());
        return false;
    }
    DCB settings{};
    settings.DCBlength = sizeof(settings);
    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = MAXDWORD;
    timeouts.ReadTotalTimeoutConstant = 200;
    if (!GetCommState(port, &settings))
    {
        failure = WindowsError(GetLastError());
        CloseHandle(port);
        return false;
    }
    settings.BaudRate = baud;
    settings.ByteSize = 8;
    settings.Parity = NOPARITY;
    settings.StopBits = ONESTOPBIT;
    settings.fBinary = TRUE;
    settings.fParity = FALSE;
    settings.fOutxCtsFlow = FALSE;
    settings.fOutxDsrFlow = FALSE;
    settings.fDtrControl = DTR_CONTROL_DISABLE;
    settings.fDsrSensitivity = FALSE;
    settings.fOutX = FALSE;
    settings.fInX = FALSE;
    settings.fErrorChar = FALSE;
    settings.fNull = FALSE;
    settings.fTXContinueOnXoff = TRUE;
    settings.fRtsControl = RTS_CONTROL_DISABLE;
    settings.fAbortOnError = FALSE;
    if (!SetCommState(port, &settings) || !SetCommTimeouts(port, &timeouts))
    {
        failure = WindowsError(GetLastError());
        CloseHandle(port);
        return false;
    }
    port_ = port;
    stopping_ = false;
    try
    {
        reader_ = std::thread([this, line = std::move(line), warning = std::move(warning),
                               error = std::move(error)] {
            profiler::LineFramer framer;
            char bytes[1024];
            while (!stopping_)
            {
                DWORD count = 0;
                if (!ReadFile(port_, bytes, sizeof(bytes), &count, nullptr))
                {
                    const DWORD code = GetLastError();
                    if (!stopping_)
                    {
                        error("Serial read failed (Windows error " + std::to_string(code) + ").");
                    }
                    return;
                }
                DWORD errors = 0;
                COMSTAT state{};
                if (!ClearCommError(port_, &errors, &state))
                {
                    const DWORD code = GetLastError();
                    if (!stopping_)
                    {
                        error("Serial status failed (Windows error " + std::to_string(code) + ").");
                    }
                    return;
                }
                if (errors != 0)
                {
                    warning("Serial communication error flags " + std::to_string(errors)
                        + "; data may have been lost.");
                    framer.DiscardUntilNewline();
                }
                framer.Feed(bytes, count, line, warning);
            }
        });
    }
    catch (const std::system_error& exception)
    {
        failure = L"Could not start the serial reader (error "
            + std::to_wstring(exception.code().value()) + L").";
        CloseHandle(port_);
        port_ = INVALID_HANDLE_VALUE;
        return false;
    }
    return true;
}

void SerialReceiver::Close()
{
    if (!IsOpen())
    {
        return;
    }
    stopping_ = true;
    if (reader_.joinable())
    {
        reader_.join();
    }
    CloseHandle(port_);
    port_ = INVALID_HANDLE_VALUE;
}
