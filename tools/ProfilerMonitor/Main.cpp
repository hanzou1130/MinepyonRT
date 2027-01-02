#include "ProfilerProtocol.h"
#include "SerialReceiver.h"

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>

#include <algorithm>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace
{
constexpr int IdPorts = 100;
constexpr int IdBaud = 101;
constexpr int IdRefresh = 102;
constexpr int IdConnect = 103;
constexpr int IdDisconnect = 104;
constexpr int IdLoadLog = 105;
constexpr UINT_PTR TimerId = 1;
constexpr UINT_PTR AnimationTimerId = 2;
constexpr std::size_t MaximumQueuedLines = 1024;
constexpr std::size_t MaximumLogCharacters = 65536;

struct Message
{
    enum class Kind { Line, Warning, Error } kind;
    std::string text;
};

struct App
{
    HWND window = nullptr;
    HWND portsLabel = nullptr;
    HWND baudLabel = nullptr;
    HWND ports = nullptr;
    HWND baud = nullptr;
    HWND refresh = nullptr;
    HWND connect = nullptr;
    HWND disconnect = nullptr;
    HWND loadLog = nullptr;
    HWND status = nullptr;
    HWND reportTime = nullptr;
    HWND rates = nullptr;
    HWND log = nullptr;
    HWND lcd = nullptr;
    HWND warning = nullptr;
    HFONT font = nullptr;
    HFONT lcdFont = nullptr;
    SerialReceiver serial;
    profiler::Parser parser;
    profiler::VirtualLcd virtualLcd;
    profiler::Report report;
    std::mutex mutex;
    std::deque<Message> queue;
    unsigned long long dropped = 0;
    unsigned long long reports = 0;
    ULONGLONG updated = 0;
    bool hasReport = false;
    bool demo = false;
    unsigned demoTick = 0;
    unsigned timerTick = 0;
    std::wstring connection;
    std::wstring logText;

    ~App()
    {
        if (font != nullptr) DeleteObject(font);
        if (lcdFont != nullptr) DeleteObject(lcdFont);
    }

    void ShowLcd()
    {
        const std::string text = virtualLcd.Text();
        // Replacing the text scrolls an edit control to the top left, so scroll back afterwards.
        const LRESULT line = SendMessageW(lcd, EM_GETFIRSTVISIBLELINE, 0, 0);
        const LRESULT index = SendMessageW(lcd, EM_LINEINDEX, line, 0);
        const int oldX = static_cast<short>(LOWORD(SendMessageW(lcd, EM_POSFROMCHAR, index, 0)));
        SendMessageW(lcd, WM_SETREDRAW, FALSE, 0);
        SetWindowTextW(lcd, std::wstring(text.begin(), text.end()).c_str());
        const int newX = static_cast<short>(LOWORD(SendMessageW(lcd, EM_POSFROMCHAR, 0, 0)));
        TEXTMETRICW metrics{};
        const HDC dc = GetDC(lcd);
        const HGDIOBJ previousFont = SelectObject(dc, lcdFont);
        GetTextMetricsW(dc, &metrics);
        SelectObject(dc, previousFont);
        ReleaseDC(lcd, dc);
        const LONG width = std::max(1L, metrics.tmAveCharWidth);
        SendMessageW(lcd, EM_LINESCROLL, (newX - oldX) / width, line);
        SendMessageW(lcd, WM_SETREDRAW, TRUE, 0);
        RedrawWindow(lcd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME);
    }

    void Queue(Message::Kind kind, const std::string& text)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (queue.size() == MaximumQueuedLines)
        {
            queue.pop_front();
            ++dropped;
        }
        queue.push_back({kind, text});
    }

    void AppendLog(const std::wstring& text)
    {
        logText += text + L"\r\n";
        if (logText.size() > MaximumLogCharacters)
        {
            logText.erase(0, logText.size() - MaximumLogCharacters);
        }
        SetWindowTextW(log, logText.c_str());
        SendMessageW(log, EM_SETSEL, logText.size(), logText.size());
        SendMessageW(log, EM_SCROLLCARET, 0, 0);
    }

    void Warn(const std::wstring& text)
    {
        SetWindowTextW(warning, text.c_str());
        AppendLog(L"[warning] " + text);
    }

    void ResetSession()
    {
        parser.Reset();
        virtualLcd.Reset();
        ShowLcd();
        report = {};
        hasReport = false;
        updated = 0;
        reports = 0;
        SetWindowTextW(reportTime, L"Last report: --");
        SetWindowTextW(warning, L"");
        SendMessageW(rates, LB_RESETCONTENT, 0, 0);
        std::lock_guard<std::mutex> lock(mutex);
        queue.clear();
        dropped = 0;
    }

    void Controls()
    {
        const bool available = !serial.IsOpen() && !demo;
        EnableWindow(ports, available);
        EnableWindow(baud, available);
        EnableWindow(refresh, available);
        EnableWindow(connect, available && SendMessageW(ports, CB_GETCURSEL, 0, 0) != CB_ERR);
        EnableWindow(disconnect, serial.IsOpen());
    }

    void Refresh()
    {
        wchar_t selected[128]{};
        GetWindowTextW(ports, selected, static_cast<int>(std::size(selected)));
        SendMessageW(ports, CB_RESETCONTENT, 0, 0);
        HKEY key = nullptr;
        LONG result = RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DEVICEMAP\\SERIALCOMM",
                                    0, KEY_QUERY_VALUE, &key);
        if (result == ERROR_FILE_NOT_FOUND)
        {
            Controls();
            return;
        }
        if (result != ERROR_SUCCESS)
        {
            Warn(L"COM port enumeration failed: " + WindowsError(static_cast<DWORD>(result)));
            Controls();
            return;
        }
        std::vector<std::wstring> found;
        for (DWORD i = 0;; ++i)
        {
            wchar_t name[256]{};
            wchar_t value[256]{};
            DWORD nameLength = static_cast<DWORD>(std::size(name));
            DWORD bytes = sizeof(value);
            DWORD type = 0;
            result = RegEnumValueW(key, i, name, &nameLength, nullptr, &type,
                                   reinterpret_cast<BYTE*>(value), &bytes);
            if (result == ERROR_NO_MORE_ITEMS)
            {
                break;
            }
            if (result != ERROR_SUCCESS)
            {
                Warn(L"COM port enumeration failed: " + WindowsError(static_cast<DWORD>(result)));
                break;
            }
            if (type == REG_SZ && bytes >= sizeof(wchar_t) && bytes <= sizeof(value))
            {
                value[std::size(value) - 1] = L'\0';
                found.emplace_back(value);
            }
        }
        RegCloseKey(key);
        std::sort(found.begin(), found.end());
        found.erase(std::unique(found.begin(), found.end()), found.end());
        for (const auto& name : found)
        {
            SendMessageW(ports, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
        }
        LRESULT selection = SendMessageW(ports, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1),
                                         reinterpret_cast<LPARAM>(selected));
        if (selection == CB_ERR && !found.empty()) selection = 0;
        if (selection != CB_ERR) SendMessageW(ports, CB_SETCURSEL, selection, 0);
        Controls();
    }

    void Connect()
    {
        wchar_t port[128]{};
        wchar_t rate[32]{};
        GetWindowTextW(ports, port, static_cast<int>(std::size(port)));
        GetWindowTextW(baud, rate, static_cast<int>(std::size(rate)));
        if (port[0] == L'\0') return;
        std::wstring failure;
        ResetSession();
        if (!serial.Open(port, static_cast<unsigned>(std::wcstoul(rate, nullptr, 10)),
                         [this](const std::string& line) { Queue(Message::Kind::Line, line); },
                         [this](const std::string& text) { Queue(Message::Kind::Warning, text); },
                         [this](const std::string& text) { Queue(Message::Kind::Error, text); },
                         failure))
        {
            Warn(L"Connection failed: " + failure);
            Controls();
            return;
        }
        connection = std::wstring(port) + L" | " + rate + L" bps | 8N1";
        Controls();
    }

    void Disconnect()
    {
        serial.Close();
        ResetSession();
        Controls();
    }

    void Apply(profiler::Report value)
    {
        report = std::move(value);
        hasReport = true;
        updated = GetTickCount64();
        ++reports;
        const std::size_t count = report.threads.size() + 2;
        const bool countChanged = SendMessageW(rates, LB_GETCOUNT, 0, 0) != static_cast<LRESULT>(count);
        if (countChanged)
        {
            const LRESULT top = SendMessageW(rates, LB_GETTOPINDEX, 0, 0);
            SendMessageW(rates, LB_RESETCONTENT, 0, 0);
            for (std::size_t i = 0; i < count; ++i)
            {
                SendMessageW(rates, LB_ADDSTRING, 0, 0);
            }
            if (top != LB_ERR) SendMessageW(rates, LB_SETTOPINDEX, static_cast<WPARAM>(top), 0);
        }
        SYSTEMTIME now{};
        GetLocalTime(&now);
        wchar_t label[160];
        swprintf_s(label, L"Last report: %02u:%02u:%02u | Reports: %llu | Reported usage; ISR attributed",
                   now.wHour, now.wMinute, now.wSecond, reports);
        SetWindowTextW(reportTime, label);
        InvalidateRect(rates, nullptr, countChanged ? TRUE : FALSE);
    }

    void DemoReport()
    {
        ++demoTick;
        Queue(Message::Kind::Line, "\x1b[1;1HMinepyonRT");
        Queue(Message::Kind::Line, "\x1b[2;1HCNT: " + std::to_string(demoTick));
        profiler::Report next;
        next.threads = {{"ThreadA", 500U + (demoTick % 20U) * 100U},
                        {"ThreadADC", 1000U + (demoTick % 30U) * 100U}};
        next.cpu = next.threads[0].rate + next.threads[1].rate;
        next.idle = 10000U - next.cpu;
        for (std::size_t i = 0; i < next.threads.size(); ++i)
        {
            char text[64];
            sprintf_s(text, "Thread%02zu [%s]: %u.%02u%%", i, next.threads[i].name.c_str(),
                      next.threads[i].rate / 100U, next.threads[i].rate % 100U);
            Queue(Message::Kind::Line, text);
        }
        for (const auto& item : {std::pair<const char*, unsigned>{"Idle", next.idle}, {"CPU", next.cpu}})
        {
            char text[64];
            sprintf_s(text, "%s: %u.%02u%%", item.first, item.second / 100U, item.second % 100U);
            Queue(Message::Kind::Line, text);
        }
    }

    void Process()
    {
        std::deque<Message> messages;
        unsigned long long lost;
        {
            std::lock_guard<std::mutex> lock(mutex);
            messages.swap(queue);
            lost = dropped;
            dropped = 0;
        }
        if (lost != 0)
        {
            parser.Reset();
            Warn(L"Receive backlog: " + std::to_wstring(lost) + L" lines dropped; resynchronizing.");
        }
        bool failed = false;
        for (const auto& message : messages)
        {
            const std::wstring text(message.text.begin(), message.text.end());
            if (message.kind == Message::Kind::Line)
            {
                if (virtualLcd.PushLine(message.text))
                {
                    ShowLcd();
                    continue;
                }
                const bool loadLine = !text.empty() && text.back() == L'%'
                    && (text.rfind(L"Thread", 0) == 0 || text.rfind(L"Idle:", 0) == 0
                        || text.rfind(L"CPU:", 0) == 0);
                if (!loadLine || SendMessageW(loadLog, BM_GETCHECK, 0, 0) == BST_CHECKED) AppendLog(text);
                auto result = parser.PushLine(message.text);
                if (result) Apply(std::move(*result));
            }
            else
            {
                parser.Reset();
                Warn(text);
                if (message.kind == Message::Kind::Error) failed = true;
            }
        }
        if (failed)
        {
            serial.Close();
            parser.Reset();
            hasReport = false;
            updated = 0;
            SendMessageW(rates, LB_RESETCONTENT, 0, 0);
            Controls();
        }
        std::wstring text = L"Disconnected - select a COM port (8N1, no flow control).";
        if (serial.IsOpen() || demo)
        {
            text = connection;
            if (updated == 0) text += L" | Waiting for a complete report...";
            else if (GetTickCount64() - updated > 3000U)
                text += L" | STALE: " + std::to_wstring((GetTickCount64() - updated) / 1000U)
                    + L" s without a complete report";
            else text += L" | Receiving";
        }
        SetWindowTextW(status, text.c_str());
    }
};

HWND Control(HWND parent, const wchar_t* type, const wchar_t* text, DWORD style, int id)
{
    return CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0,
                           parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                           GetModuleHandleW(nullptr), nullptr);
}

void Layout(App& app, int width, int height)
{
    const int margin = 14;
    const int inner = std::max(400, width - margin * 2);
    int x = margin;
    MoveWindow(app.portsLabel, x, 16, 62, 22, TRUE); x += 65;
    MoveWindow(app.ports, x, 12, 105, 300, TRUE); x += 112;
    MoveWindow(app.baudLabel, x, 16, 40, 22, TRUE); x += 43;
    MoveWindow(app.baud, x, 12, 120, 300, TRUE); x += 127;
    MoveWindow(app.refresh, x, 12, 80, 27, TRUE); x += 87;
    MoveWindow(app.connect, x, 12, 80, 27, TRUE); x += 87;
    MoveWindow(app.disconnect, x, 12, 100, 27, TRUE);
    MoveWindow(app.status, margin, 47, inner - 180, 23, TRUE);
    MoveWindow(app.loadLog, margin + inner - 175, 47, 175, 23, TRUE);
    MoveWindow(app.reportTime, margin, 73, inner, 23, TRUE);
    const int body = std::max(200, height - 150);
    const int topHeight = body / 2;
    const int ratesWidth = width / 2;
    const int lcdLeft = margin + ratesWidth + 5;
    MoveWindow(app.rates, margin, 100, ratesWidth, topHeight, TRUE);
    MoveWindow(app.lcd, lcdLeft, 100, width - margin - lcdLeft, topHeight, TRUE);
    MoveWindow(app.log, margin, 100 + topHeight + 6, width - margin * 2, body - topHeight - 6, TRUE);
    MoveWindow(app.warning, margin, height - 40, inner, 28, TRUE);
}

void DrawRate(App& app, const DRAWITEMSTRUCT& item)
{
    if (item.itemID == static_cast<UINT>(-1) || !app.hasReport) return;
    const std::size_t index = item.itemID;
    if (index >= app.report.threads.size() + 2) return;
    const int width = item.rcItem.right - item.rcItem.left;
    const int height = item.rcItem.bottom - item.rcItem.top;
    if (width <= 0 || height <= 0) return;
    HDC dc = CreateCompatibleDC(item.hDC);
    if (dc == nullptr)
    {
        OutputDebugStringW(L"Profiler Monitor: failed to create drawing DC.\n");
        return;
    }
    HBITMAP bitmap = CreateCompatibleBitmap(item.hDC, width, height);
    if (bitmap == nullptr)
    {
        OutputDebugStringW(L"Profiler Monitor: failed to create drawing bitmap.\n");
        DeleteDC(dc);
        return;
    }
    HGDIOBJ previousBitmap = SelectObject(dc, bitmap);
    if (previousBitmap == nullptr || previousBitmap == HGDI_ERROR)
    {
        OutputDebugStringW(L"Profiler Monitor: failed to select drawing bitmap.\n");
        DeleteObject(bitmap);
        DeleteDC(dc);
        return;
    }
    SetWindowOrgEx(dc, item.rcItem.left, item.rcItem.top, nullptr);
    const unsigned rate = index == 0 ? app.report.cpu : index == 1 ? app.report.idle
        : app.report.threads[index - 2].rate;
    std::wstring label;
    if (index == 0) label = L"CPU";
    else if (index == 1) label = L"Idle";
    else
    {
        const auto& name = app.report.threads[index - 2].name;
        label.assign(name.begin(), name.end());
    }
    HFONT previousFont = static_cast<HFONT>(SelectObject(dc, app.font));
    FillRect(dc, &item.rcItem, reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1));
    SetBkMode(dc, TRANSPARENT);
    RECT text = item.rcItem;
    text.left += 8;
    text.right = text.left + 105;
    DrawTextW(dc, label.c_str(), -1, &text, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT bar = item.rcItem;
    bar.left += 120;
    bar.right -= 85;
    bar.top += 7;
    bar.bottom -= 7;
    FillRect(dc, &bar, reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1));
    RECT fill = bar;
    fill.right = fill.left + static_cast<LONG>((bar.right - bar.left) * rate / 10000U);
    HBRUSH brush = CreateSolidBrush(RGB(46, 160, 82));
    if (brush != nullptr)
    {
        FillRect(dc, &fill, brush);
        DeleteObject(brush);
    }
    if (fill.right > fill.left)
    {
        const int saved = SaveDC(dc);
        if (saved != 0)
        {
            IntersectClipRect(dc, fill.left, fill.top, fill.right, fill.bottom);
            const int lightWidth = 120;
            const int spacing = 220;
            const int offset = static_cast<int>((GetTickCount64() / 20U) % static_cast<unsigned>(spacing));
            for (int x = bar.left + offset - spacing; x < fill.right; x += spacing)
            {
                TRIVERTEX vertices[] = {
                    {x, bar.top, 46U << 8, 160U << 8, 82U << 8, 0},
                    {x + lightWidth / 2, bar.bottom, 145U << 8, 235U << 8, 165U << 8, 0},
                    {x + lightWidth / 2, bar.top, 145U << 8, 235U << 8, 165U << 8, 0},
                    {x + lightWidth, bar.bottom, 46U << 8, 160U << 8, 82U << 8, 0}
                };
                GRADIENT_RECT sections[] = {{0, 1}, {2, 3}};
                GradientFill(dc, vertices, 4, sections, 2, GRADIENT_FILL_RECT_H);
            }
            RestoreDC(dc, saved);
        }
    }
    wchar_t value[32];
    swprintf_s(value, L"%u.%02u%%", rate / 100U, rate % 100U);
    text = item.rcItem;
    text.left = text.right - 80;
    text.right -= 8;
    DrawTextW(dc, value, -1, &text, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    BitBlt(item.hDC, item.rcItem.left, item.rcItem.top, width, height,
           dc, item.rcItem.left, item.rcItem.top, SRCCOPY);
    SelectObject(dc, previousFont);
    SelectObject(dc, previousBitmap);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE)
    {
        app = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        app->window = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    if (app == nullptr) return DefWindowProcW(hwnd, message, wParam, lParam);
    switch (message)
    {
    case WM_CREATE:
    {
        HDC dc = GetDC(hwnd);
        if (dc == nullptr)
        {
            MessageBoxW(hwnd, L"Could not determine the display DPI.", L"Font error",
                        MB_OK | MB_ICONERROR);
            return -1;
        }
        const int fontHeight = -std::max(1, 16 - MulDiv(2, GetDeviceCaps(dc, LOGPIXELSY), 72));
        ReleaseDC(hwnd, dc);
        app->font = CreateFontW(fontHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Meiryo UI");
        if (app->font == nullptr)
        {
            MessageBoxW(hwnd, L"Meiryo UI font creation failed.", L"Font error",
                        MB_OK | MB_ICONERROR);
            return -1;
        }
        app->portsLabel = Control(hwnd, L"STATIC", L"COM port", 0, 0);
        app->baudLabel = Control(hwnd, L"STATIC", L"Baud", 0, 0);
        app->ports = Control(hwnd, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, IdPorts);
        app->baud = Control(hwnd, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, IdBaud);
        app->refresh = Control(hwnd, L"BUTTON", L"Refresh", BS_PUSHBUTTON | WS_TABSTOP, IdRefresh);
        app->connect = Control(hwnd, L"BUTTON", L"Connect", BS_PUSHBUTTON | WS_TABSTOP, IdConnect);
        app->disconnect = Control(hwnd, L"BUTTON", L"Disconnect", BS_PUSHBUTTON | WS_TABSTOP, IdDisconnect);
        app->status = Control(hwnd, L"STATIC", L"", 0, 0);
        app->loadLog = Control(hwnd, L"BUTTON", L"Log thread load", BS_AUTOCHECKBOX | WS_TABSTOP, IdLoadLog);
        app->reportTime = Control(hwnd, L"STATIC", L"Last report: --", 0, 0);
        app->rates = Control(hwnd, L"LISTBOX", L"", LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT
                             | WS_VSCROLL | WS_BORDER, 0);
        app->log = Control(hwnd, L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL
                           | ES_AUTOHSCROLL | WS_VSCROLL | WS_HSCROLL | WS_BORDER, 0);
        app->warning = Control(hwnd, L"STATIC", L"", 0, 0);
        app->lcd = Control(hwnd, L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL
                           | ES_AUTOHSCROLL | WS_VSCROLL | WS_HSCROLL | WS_BORDER, 0);
        app->lcdFont = CreateFontW(fontHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                   CLEARTYPE_QUALITY, FIXED_PITCH | FF_DONTCARE, L"Consolas");
        if (app->lcd == nullptr || app->lcdFont == nullptr) return -1;
        SendMessageW(app->lcd, WM_SETFONT, reinterpret_cast<WPARAM>(app->lcdFont), TRUE);
        app->ShowLcd();
        for (HWND child : {app->portsLabel, app->baudLabel, app->ports, app->baud,
                           app->refresh, app->connect, app->disconnect,
                           app->status, app->loadLog, app->reportTime, app->rates, app->log, app->warning})
        {
            if (child == nullptr) return -1;
            SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(app->font), TRUE);
        }
        SendMessageW(app->loadLog, BM_SETCHECK, BST_CHECKED, 0);
        SendMessageW(app->rates, LB_SETITEMHEIGHT, 0, 20);
        SendMessageW(app->log, EM_SETLIMITTEXT, MaximumLogCharacters, 0);
        for (const wchar_t* rate : {L"115200", L"460800", L"921600", L"1000000", L"3000000"})
            SendMessageW(app->baud, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(rate));
        SendMessageW(app->baud, CB_SETCURSEL, 4, 0);
        if (app->demo)
        {
            app->connection = L"DEMO - no serial port is open";
            app->DemoReport();
        }
        else app->Refresh();
        app->Controls();
        if (SetTimer(hwnd, TimerId, 100, nullptr) == 0)
        {
            MessageBoxW(hwnd, WindowsError(GetLastError()).c_str(), L"Timer error", MB_OK | MB_ICONERROR);
            return -1;
        }
        if (SetTimer(hwnd, AnimationTimerId, 16, nullptr) == 0)
        {
            MessageBoxW(hwnd, WindowsError(GetLastError()).c_str(), L"Animation timer error", MB_OK | MB_ICONERROR);
            return -1;
        }
        return 0;
    }
    case WM_SIZE:
        Layout(*app, LOWORD(lParam), HIWORD(lParam));
        return 0;
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(lParam)->ptMinTrackSize = {670, 420};
        return 0;
    case WM_COMMAND:
        if (LOWORD(wParam) == IdRefresh && HIWORD(wParam) == BN_CLICKED) app->Refresh();
        else if (LOWORD(wParam) == IdConnect && HIWORD(wParam) == BN_CLICKED) app->Connect();
        else if (LOWORD(wParam) == IdDisconnect && HIWORD(wParam) == BN_CLICKED) app->Disconnect();
        else if (LOWORD(wParam) == IdPorts && HIWORD(wParam) == CBN_SELCHANGE) app->Controls();
        return 0;
    case WM_DRAWITEM:
        if (reinterpret_cast<DRAWITEMSTRUCT*>(lParam)->hwndItem == app->rates)
        {
            DrawRate(*app, *reinterpret_cast<DRAWITEMSTRUCT*>(lParam));
            return TRUE;
        }
        break;
    case WM_CTLCOLORSTATIC:
        /* A read-only edit control also sends this message. */
        if (reinterpret_cast<HWND>(lParam) == app->log)
        {
            SetBkColor(reinterpret_cast<HDC>(wParam), RGB(255, 255, 255));
            return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
        }
        if (reinterpret_cast<HWND>(lParam) == app->lcd)
        {
            const HDC dc = reinterpret_cast<HDC>(wParam);
            SetTextColor(dc, RGB(255, 255, 255));
            SetBkColor(dc, RGB(0x60, 0x60, 0xFF));
            SetDCBrushColor(dc, RGB(0x60, 0x60, 0xFF));
            return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
        }
        break;
    case WM_TIMER:
        if (wParam == TimerId)
        {
            if (app->demo && (++app->timerTick % 10U) == 0U) app->DemoReport();
            app->Process();
        }
        else if (wParam == AnimationTimerId && app->hasReport)
        {
            InvalidateRect(app->rates, nullptr, FALSE);
        }
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, TimerId);
        KillTimer(hwnd, AnimationTimerId);
        app->serial.Close();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show)
{
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv == nullptr)
    {
        MessageBoxW(nullptr, WindowsError(GetLastError()).c_str(), L"Command line error", MB_OK | MB_ICONERROR);
        return 1;
    }
    const bool valid = argc == 1 || (argc == 2 && std::wstring(argv[1]) == L"--demo");
    const bool demo = argc == 2 && valid;
    LocalFree(argv);
    if (!valid)
    {
        MessageBoxW(nullptr, L"Usage: ProfilerMonitor.exe [--demo]", L"Profiler Monitor", MB_OK | MB_ICONERROR);
        return 2;
    }
    WNDCLASSEXW cls{};
    cls.cbSize = sizeof(cls);
    cls.lpfnWndProc = WindowProc;
    cls.hInstance = instance;
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    cls.lpszClassName = L"MinepyonRTProfilerMonitor";
    if (!RegisterClassExW(&cls))
    {
        MessageBoxW(nullptr, WindowsError(GetLastError()).c_str(), L"Window class error", MB_OK | MB_ICONERROR);
        return 1;
    }
    App app;
    app.demo = demo;
    HWND window = CreateWindowExW(0, cls.lpszClassName,
        demo ? L"MinepyonRT Profiler [DEMO]" : L"MinepyonRT Profiler",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 680, 540,
        nullptr, nullptr, instance, &app);
    if (window == nullptr)
    {
        MessageBoxW(nullptr, WindowsError(GetLastError()).c_str(), L"Window creation error", MB_OK | MB_ICONERROR);
        return 1;
    }
    ShowWindow(window, show);
    UpdateWindow(window);
    MSG message;
    BOOL result;
    while ((result = GetMessageW(&message, nullptr, 0, 0)) > 0)
    {
        if (!IsDialogMessageW(window, &message))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (result == -1)
    {
        MessageBoxW(nullptr, WindowsError(GetLastError()).c_str(), L"Message loop error", MB_OK | MB_ICONERROR);
        return 1;
    }
    return static_cast<int>(message.wParam);
}
