#include "ProfilerProtocol.h"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace
{
void Check(bool condition, const char* message)
{
    if (!condition)
    {
        std::cerr << message << '\n';
        std::exit(1);
    }
}
}

int main()
{
    profiler::Parser parser;
    Check(!parser.PushLine("Thread01: 10.00%"), "Accepted partial thread list");
    Check(!parser.PushLine("Idle: 90.00%"), "Accepted partial idle");
    Check(!parser.PushLine("CPU: 10.00%"), "Accepted incomplete report");
    parser.PushLine("Thread00 [ThreadA]:  33.33%\r");
    parser.PushLine("unrelated log");
    parser.PushLine("Thread01 [ThreadADC]:  33.33%");
    parser.PushLine("Thread02 [ThreadINT]:   0.00%");
    parser.PushLine("Idle:      33.33%");
    auto report = parser.PushLine("CPU:       66.66%");
    Check(report && report->threads.size() == 3 && report->threads[1].rate == 3333
        && report->threads[1].name == "ThreadADC"
        && report->idle == 3333 && report->cpu == 6666, "Valid named report differs");
    parser.PushLine("Thread00: 1.00%");
    parser.PushLine("Thread02: 2.00%");
    parser.PushLine("Idle: 97.00%");
    Check(!parser.PushLine("CPU: 3.00%"), "Accepted missing thread");
    parser.PushLine("Thread00: 1.00%");
    parser.PushLine("Thread01: bad");
    parser.PushLine("Idle: 99.00%");
    Check(!parser.PushLine("CPU: 1.00%"), "Accepted invalid rate");
    parser.PushLine("Thread00: 1.00%");
    parser.PushLine("Idle: 99.00%");
    Check(!parser.PushLine("CPU: 100.01%"), "Accepted out-of-range rate");
    parser.PushLine("Thread00: 1.00%");
    parser.PushLine("ThreadMonitor: no samples");
    parser.PushLine("Idle: 99.00%");
    Check(!parser.PushLine("CPU: 1.00%"), "Accepted no-samples frame");
    parser.PushLine("Thread00: 1.00%");
    parser.PushLine("ThreadMonitor: no elapsed time");
    parser.PushLine("Idle: 99.00%");
    Check(!parser.PushLine("CPU: 1.00%"), "Accepted no-elapsed-time frame");
    parser.PushLine("Thread00: 20.00%");
    parser.PushLine("Idle: 80.00%");
    parser.Reset();
    Check(!parser.PushLine("CPU: 20.00%"), "Accepted stale connection frame");
    for (unsigned i = 0; i < 16; ++i)
    {
        const std::string number = i < 10 ? "0" + std::to_string(i) : std::to_string(i);
        parser.PushLine("Thread" + number + ": 0.00%");
    }
    parser.PushLine("Idle: 100.00%");
    report = parser.PushLine("CPU: 0.00%");
    Check(report && report->threads.size() == 16 && report->threads[0].name == "Thread00"
        && report->idle == 10000, "16-thread legacy report failed");
    parser.PushLine("Thread00: 0.00%");
    parser.PushLine("Idle: 100.00%");
    report = parser.PushLine("CPU: 0.00%");
    Check(report && report->threads.size() == 1, "Previous thread count retained");
    parser.PushLine("Thread00: 0.00%");
    parser.PushLine("Idle: 100.00%");
    parser.PushLine("Idle: 100.00%");
    Check(!parser.PushLine("CPU: 0.00%"), "Duplicate idle accepted");

    profiler::LineFramer framer;
    std::vector<std::string> lines;
    std::vector<std::string> warnings;
    auto line = [&](const std::string& value) { lines.push_back(value); };
    auto warning = [&](const std::string& value) { warnings.push_back(value); };
    std::string data = "Thread00: 1.00%\r\nIdle: 99.00%\r\nCPU: 1.00%\r\n";
    for (char byte : data)
    {
        framer.Feed(&byte, 1, line, warning);
    }
    Check(lines.size() == 3 && lines[0] == "Thread00: 1.00%" && warnings.empty(),
        "Fragmented CRLF framing failed");
    data = std::string(profiler::LineFramer::MaximumLineLength + 1, 'x') + "\nnext\n";
    framer.Feed(data.data(), data.size(), line, warning);
    Check(warnings.size() == 1 && lines.size() == 4 && lines.back() == "next",
        "Overlong line recovery failed");
    const char bad[] = {0, static_cast<char>(0xff), '\n'};
    framer.Feed(bad, sizeof(bad), line, warning);
    Check(warnings.size() == 2 && lines.back() == "??", "Invalid byte warning failed");
    data = "incomplete";
    framer.Feed(data.data(), data.size(), line, warning);
    framer.DiscardUntilNewline();
    data = "corrupted\nrecovered\n";
    framer.Feed(data.data(), data.size(), line, warning);
    Check(lines.size() == 6 && lines.back() == "recovered",
        "Serial error did not discard the affected line");

    profiler::VirtualLcd lcd;
    data = "\x1b[2;19HABC\r\n";
    framer.Feed(data.data(), data.size(), line, warning);
    Check(lcd.PushLine(lines.back()), "Positioned write rejected");
    Check(!lcd.PushLine("CPU: 1.00%"), "Log line written to the LCD");
    Check(lcd.PushLine("\x1b[2;1Hxy"), "Overwrite rejected");
    Check(lcd.Text() == "\r\nxy" + std::string(16, ' ') + "ABC\r\n", "Virtual LCD contents differ");
    std::cout << "Profiler protocol tests passed.\n";
}
