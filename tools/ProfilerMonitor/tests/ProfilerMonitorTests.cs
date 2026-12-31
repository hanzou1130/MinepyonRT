using System;
using System.Collections.Generic;
using System.Globalization;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace MinepyonRT.ProfilerMonitor.Tests
{
    internal static class Program
    {
        private static void Check(bool condition, string message)
        {
            if (!condition) throw new InvalidOperationException(message);
        }

        private static ProfilerReport Feed(ProfilerParser parser, params string[] lines)
        {
            ProfilerReport last = null;
            foreach (string line in lines)
            {
                ProfilerReport report = parser.PushLine(line);
                if (report != null) last = report;
            }
            return last;
        }

        private static void TestReports()
        {
            ProfilerParser parser = new ProfilerParser();
            CultureInfo original = Thread.CurrentThread.CurrentCulture;
            try
            {
                Thread.CurrentThread.CurrentCulture = CultureInfo.GetCultureInfo("de-DE");
                ProfilerReport report = Feed(parser, "Thread00:  33.33%\r",
                    "unrelated application log", "Thread01:  33.33%", "Thread02:   0.00%",
                    "Idle:      33.33%", "CPU:       66.66%");
                Check(report != null && report.Threads.Count == 3, "Complete report not parsed.");
                Check(report.Cpu == 66.66M && report.Idle == 33.33M
                    && report.Threads[1].Percent == 33.33M, "Rates changed with host culture.");
                Check(Feed(parser, "Thread01: 10.00%", "Idle: 90.00%", "CPU: 10.00%") == null,
                    "A partial report was published.");
                Check(Feed(parser, "Thread00: 10.00%", "Thread02: 20.00%", "Idle: 70.00%",
                    "CPU: 30.00%") == null, "A report with a missing thread was published.");
                Check(Feed(parser, "Thread00: 10.00%", "Thread01: bad", "Idle: 90.00%",
                    "CPU: 10.00%") == null, "A malformed report was published.");
                Check(Feed(parser, "Thread00: 10.00%", "Idle: 90.00%", "CPU: 100.01%") == null,
                    "A rate above 100 percent was accepted.");
                Check(Feed(parser, "Thread00: 10.00%", "Idle: 90.00%", "Idle: 90.00%",
                    "CPU: 10.00%") == null, "Duplicate Idle lines were accepted.");
                report = Feed(parser, "Thread00: 10.00%", "Thread00: 20.00%",
                    "Idle: 80.00%", "CPU: 20.00%");
                Check(report != null && report.Threads[0].Percent == 20M,
                    "A new report did not replace an incomplete frame.");
                Check(Feed(parser, "Thread00: 10.00%", "ThreadMonitor: no samples",
                    "Idle: 90.00%", "CPU: 10.00%") == null, "No-samples did not reset the frame.");
                Feed(parser, "Thread00: 20.00%", "Idle: 80.00%");
                parser.Reset();
                Check(parser.PushLine("CPU: 20.00%") == null, "A reconnect reused an old frame.");
                for (int i = 0; i < 16; i++)
                {
                    parser.PushLine("Thread" + i.ToString("D2", CultureInfo.InvariantCulture) + ": 0.00%");
                }
                parser.PushLine("Idle: 100.00%");
                report = parser.PushLine("CPU: 0.00%");
                Check(report != null && report.Threads.Count == 16 && report.Idle == 100M,
                    "The 16-thread report was not parsed.");
                report = Feed(parser, "Thread00: 100.00%", "Idle: 0.00%", "CPU: 100.00%");
                Check(report != null && report.Threads.Count == 1, "Previous thread rows leaked into a new report.");
            }
            finally
            {
                Thread.CurrentThread.CurrentCulture = original;
            }
        }

        private static void TestSerialFraming()
        {
            SerialLineFramer framer = new SerialLineFramer();
            List<string> lines = new List<string>();
            List<string> warnings = new List<string>();
            byte[] data = Encoding.ASCII.GetBytes("Thread00: 1.00%\r\nIdle: 99.00%\r\nCPU: 1.00%\r\n");
            foreach (byte value in data)
            {
                framer.Feed(new[] { value }, 1, lines.Add, warnings.Add);
            }
            Check(lines.Count == 3 && lines[0] == "Thread00: 1.00%" && lines[2] == "CPU: 1.00%",
                "Fragmented CRLF lines were not preserved.");
            Check(warnings.Count == 0, "Valid ASCII generated a warning.");
            data = Encoding.ASCII.GetBytes(new string('x', SerialLineFramer.MaximumLineLength + 1)
                + "\nThread00: 0.00%\n");
            framer.Feed(data, data.Length, lines.Add, warnings.Add);
            Check(warnings.Count == 1 && lines.Count == 4 && lines[3] == "Thread00: 0.00%",
                "Oversized line recovery failed.");
            framer.Feed(new byte[] { 0, 255, 10 }, 3, lines.Add, warnings.Add);
            Check(warnings.Count == 2 && lines[4] == "??", "Invalid serial bytes were silently discarded.");
        }

        private static void TestWindow()
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            using (MainForm form = new MainForm(true))
            {
                form.Show();
                form.ProcessInbox();
                form.QueueLine("Thread00: 12.34%");
                form.QueueLine("Thread01: 23.45%");
                form.QueueLine("Idle: 64.21%");
                form.QueueLine("CPU: 35.79%");
                form.ProcessInbox();
                Application.DoEvents();
                Check(((ProgressBar)form.Controls.Find("CpuProgress", true)[0]).Value == 3579,
                    "The CPU bar was not updated.");
                Check(((Label)form.Controls.Find("IdleValue", true)[0]).Text == "64.21%",
                    "The Idle label was not updated.");
                Check(((ProgressBar)form.Controls.Find("Thread01Progress", true)[0]).Value == 2345,
                    "The thread bar was not updated.");
                form.QueueLine("Thread00: 0.00%");
                form.QueueLine("Idle: 100.00%");
                form.QueueLine("CPU: 0.00%");
                form.ProcessInbox();
                Check(form.Controls.Find("Thread01Progress", true).Length == 0,
                    "An old thread remained after a shorter report.");
                for (int i = 0; i < 2000; i++) form.QueueLine("log " + i);
                form.ProcessInbox();
                TextBox log = (TextBox)form.Controls.Find("RawLog", true)[0];
                Check(log.Text.Contains("lines dropped"), "Receive backlog loss was not reported.");
                for (int i = 0; i < 100; i++)
                {
                    form.QueueLine(new string('x', 1000));
                    form.ProcessInbox();
                }
                Check(log.TextLength <= 65536, "The raw log was not bounded.");
                form.Close();
            }
        }

        [STAThread]
        private static int Main(string[] args)
        {
            Check(args.Length == 0 || (args.Length == 1 && args[0] == "--window"),
                "Usage: ProfilerMonitor.Tests.exe [--window]");
            TestReports();
            TestSerialFraming();
            if (args.Length == 1)
            {
                TestWindow();
                Console.WriteLine("Profiler Monitor: window tests passed.");
            }
            Console.WriteLine("Profiler Monitor: parser and serial framing tests passed.");
            return 0;
        }
    }
}
