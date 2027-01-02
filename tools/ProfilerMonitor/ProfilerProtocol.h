#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace profiler
{
struct ThreadRate
{
    std::string name;
    unsigned rate = 0;
};

struct Report
{
    std::vector<ThreadRate> threads;
    unsigned idle = 0;
    unsigned cpu = 0;
};

class Parser
{
public:
    void Reset();
    std::optional<Report> PushLine(std::string_view line);

private:
    Report pending_;
    bool collecting_ = false;
    bool hasIdle_ = false;
};

class VirtualLcd
{
public:
    void Reset();
    // Returns false for lines that are not a positioned write.
    bool PushLine(const std::string& line);
    std::string Text() const;

private:
    std::vector<std::string> rows_;
};

class LineFramer
{
public:
    static constexpr std::size_t MaximumLineLength = 4096;
    using Sink = std::function<void(const std::string&)>;
    void Feed(const char* data, std::size_t size, const Sink& line, const Sink& warning);
    void DiscardUntilNewline();

private:
    std::string pending_;
    bool discarding_ = false;
    bool invalid_ = false;
};
}
