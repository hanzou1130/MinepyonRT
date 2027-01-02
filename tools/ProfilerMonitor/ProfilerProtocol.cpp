#include "ProfilerProtocol.h"

#include <cstdio>
#include <utility>

namespace profiler
{
namespace
{
bool ParseRate(std::string_view text, unsigned& result)
{
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t'))
    {
        text.remove_prefix(1);
    }
    const auto point = text.find('.');
    if (point == std::string_view::npos || point < 1 || point > 3
        || text.size() != point + 4 || text.back() != '%')
    {
        return false;
    }
    unsigned value = 0;
    for (std::size_t i = 0; i < text.size() - 1; ++i)
    {
        if (i == point)
        {
            continue;
        }
        if (text[i] < '0' || text[i] > '9')
        {
            return false;
        }
        value = value * 10U + static_cast<unsigned>(text[i] - '0');
    }
    result = value;
    return value <= 10000U;
}
}

void Parser::Reset()
{
    pending_ = Report{};
    collecting_ = false;
    hasIdle_ = false;
}

std::optional<Report> Parser::PushLine(std::string_view line)
{
    while (!line.empty() && line.back() == '\r')
    {
        line.remove_suffix(1);
    }
    const auto colon = line.find(':');
    if (colon == std::string_view::npos)
    {
        if (line.substr(0, 6) == "Thread" || line == "Idle" || line == "CPU")
        {
            Reset();
        }
        return std::nullopt;
    }
    const auto label = line.substr(0, colon);
    if (label == "ThreadMonitor")
    {
        Reset();
        return std::nullopt;
    }
    const bool isThread = label.substr(0, 6) == "Thread";
    if (!isThread && label != "Idle" && label != "CPU")
    {
        return std::nullopt;
    }
    unsigned rate;
    if (!ParseRate(line.substr(colon + 1), rate))
    {
        Reset();
        return std::nullopt;
    }
    if (isThread)
    {
        const auto threadLabel = label.substr(6);
        const auto nameSeparator = threadLabel.find(" [");
        const auto digits = nameSeparator == std::string_view::npos
            ? threadLabel : threadLabel.substr(0, nameSeparator);
        unsigned index = 0;
        if (digits.size() < 2 || digits.size() > 3)
        {
            Reset();
            return std::nullopt;
        }
        for (char digit : digits)
        {
            if (digit < '0' || digit > '9')
            {
                Reset();
                return std::nullopt;
            }
            index = index * 10U + static_cast<unsigned>(digit - '0');
        }
        std::string name(label);
        if (nameSeparator != std::string_view::npos)
        {
            const auto namedSuffix = threadLabel.substr(nameSeparator);
            if (namedSuffix.size() < 4 || namedSuffix[0] != ' '
                || namedSuffix[1] != '[' || namedSuffix.back() != ']')
            {
                Reset();
                return std::nullopt;
            }
            const auto nameLength = namedSuffix.size() - 3;
            if (nameLength == 0)
            {
                Reset();
                return std::nullopt;
            }
            name.assign(namedSuffix.substr(2, nameLength));
        }
        if (index == 0)
        {
            Reset();
            collecting_ = true;
        }
        if (!collecting_)
        {
            return std::nullopt;
        }
        if (hasIdle_ || index != pending_.threads.size() || index > 255U)
        {
            Reset();
            return std::nullopt;
        }
        pending_.threads.push_back({std::move(name), rate});
    }
    else if (label == "Idle")
    {
        if (!collecting_ || hasIdle_)
        {
            Reset();
            return std::nullopt;
        }
        pending_.idle = rate;
        hasIdle_ = true;
    }
    else
    {
        if (!collecting_ || !hasIdle_)
        {
            Reset();
            return std::nullopt;
        }
        pending_.cpu = rate;
        Report complete = std::move(pending_);
        Reset();
        return complete;
    }
    return std::nullopt;
}

void VirtualLcd::Reset()
{
    rows_.clear();
}

bool VirtualLcd::PushLine(const std::string& line)
{
    unsigned row = 0;
    unsigned column = 0;
    int length = 0;
    // The field width bounds the buffer size even if the serial data is garbled.
    if (sscanf_s(line.c_str(), "\x1b[%3u;%3uH%n", &row, &column, &length) != 2 || length == 0)
    {
        return false;
    }
    // ANSI positions count from 1, and 0 means 1.
    row = row > 0U ? row - 1U : 0U;
    column = column > 0U ? column - 1U : 0U;
    const std::string text = line.substr(length);
    if (rows_.size() <= row) rows_.resize(row + 1U);
    std::string& cells = rows_[row];
    if (cells.size() < column + text.size()) cells.resize(column + text.size(), ' ');
    cells.replace(column, text.size(), text);
    return true;
}

std::string VirtualLcd::Text() const
{
    std::string text;
    for (const std::string& row : rows_)
    {
        text += row + "\r\n";
    }
    return text;
}

void LineFramer::Feed(const char* data, std::size_t size, const Sink& line, const Sink& warning)
{
    for (std::size_t i = 0; i < size; ++i)
    {
        const auto value = static_cast<unsigned char>(data[i]);
        if (value == '\n')
        {
            if (!discarding_)
            {
                while (!pending_.empty() && pending_.back() == '\r')
                {
                    pending_.pop_back();
                }
                line(pending_);
            }
            pending_.clear();
            discarding_ = false;
            invalid_ = false;
        }
        else if (!discarding_)
        {
            if (pending_.size() == MaximumLineLength)
            {
                pending_.clear();
                discarding_ = true;
                warning("Serial line exceeded 4096 bytes; discarded until the next LF.");
            }
            else if ((value < 32U && value != '\t' && value != '\r' && value != 0x1BU) || value > 126U)
            {
                if (!invalid_)
                {
                    warning("Non-ASCII/control bytes received; check the port and baud rate.");
                    invalid_ = true;
                }
                pending_.push_back('?');
            }
            else
            {
                pending_.push_back(static_cast<char>(value));
            }
        }
    }
}

void LineFramer::DiscardUntilNewline()
{
    pending_.clear();
    discarding_ = true;
    invalid_ = false;
}
}
