using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;

namespace MinepyonRT.ProfilerMonitor
{
    internal sealed class ThreadUsage
    {
        public int Index { get; private set; }
        public decimal Percent { get; private set; }

        public ThreadUsage(int index, decimal percent)
        {
            Index = index;
            Percent = percent;
        }
    }

    internal sealed class ProfilerReport
    {
        public ReadOnlyCollection<ThreadUsage> Threads { get; private set; }
        public decimal Cpu { get; private set; }
        public decimal Idle { get; private set; }

        public ProfilerReport(List<ThreadUsage> threads, decimal cpu, decimal idle)
        {
            Threads = new List<ThreadUsage>(threads).AsReadOnly();
            Cpu = cpu;
            Idle = idle;
        }
    }

    internal sealed class ProfilerParser
    {
        private static readonly Regex RateLine = new Regex(
            @"^(?<label>Thread(?<index>[0-9]{2,3})|Idle|CPU):[ \t]*(?<rate>[0-9]{1,3}\.[0-9]{2})%$",
            RegexOptions.Compiled | RegexOptions.CultureInvariant);
        private readonly List<ThreadUsage> threads = new List<ThreadUsage>();
        private bool collecting;
        private bool hasIdle;
        private decimal idle;

        public void Reset()
        {
            threads.Clear();
            collecting = false;
            hasIdle = false;
        }

        public ProfilerReport PushLine(string line)
        {
            line = line.TrimEnd('\r');
            Match match = RateLine.Match(line);
            if (!match.Success)
            {
                if (line.StartsWith("Thread", StringComparison.Ordinal)
                    || line.StartsWith("Idle:", StringComparison.Ordinal)
                    || line.StartsWith("CPU:", StringComparison.Ordinal))
                {
                    Reset();
                }
                return null;
            }

            decimal percent;
            if (!decimal.TryParse(match.Groups["rate"].Value,
                NumberStyles.AllowDecimalPoint, CultureInfo.InvariantCulture, out percent)
                || percent > 100M)
            {
                Reset();
                return null;
            }

            string label = match.Groups["label"].Value;
            if (match.Groups["index"].Success)
            {
                int index = int.Parse(match.Groups["index"].Value, CultureInfo.InvariantCulture);
                if (index == 0)
                {
                    Reset();
                    collecting = true;
                }
                if (!collecting)
                {
                    return null;
                }
                if (hasIdle || index != threads.Count || index > byte.MaxValue)
                {
                    Reset();
                    return null;
                }
                threads.Add(new ThreadUsage(index, percent));
            }
            else if (label == "Idle")
            {
                if (!collecting || hasIdle)
                {
                    Reset();
                    return null;
                }
                idle = percent;
                hasIdle = true;
            }
            else
            {
                ProfilerReport report = collecting && hasIdle
                    ? new ProfilerReport(threads, percent, idle) : null;
                Reset();
                return report;
            }
            return null;
        }
    }

    internal sealed class SerialLineFramer
    {
        public const int MaximumLineLength = 4096;
        private readonly StringBuilder pending = new StringBuilder();
        private bool discarding;
        private bool invalidBytes;

        public void Feed(byte[] data, int count, Action<string> line, Action<string> warning)
        {
            for (int i = 0; i < count; i++)
            {
                byte value = data[i];
                if (value == 10)
                {
                    if (!discarding)
                    {
                        line(pending.ToString().TrimEnd('\r'));
                    }
                    pending.Clear();
                    discarding = false;
                    invalidBytes = false;
                }
                else if (!discarding)
                {
                    if (pending.Length == MaximumLineLength)
                    {
                        pending.Clear();
                        discarding = true;
                        warning("Serial line exceeded 4096 bytes; discarded until the next LF.");
                        continue;
                    }
                    if ((value < 32 && value != 9 && value != 13) || value > 126)
                    {
                        if (!invalidBytes)
                        {
                            warning("Non-ASCII/control bytes received; check the port and baud rate.");
                            invalidBytes = true;
                        }
                        pending.Append('?');
                    }
                    else
                    {
                        pending.Append((char)value);
                    }
                }
            }
        }
    }
}
