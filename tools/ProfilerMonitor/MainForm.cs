using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.IO.Ports;
using System.Text;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace MinepyonRT.ProfilerMonitor
{
    internal sealed class UsageRow : UserControl
    {
        private readonly ProgressBar bar;
        private readonly Label value;

        public UsageRow(string name, string title)
        {
            Name = name;
            Height = 40;
            Dock = DockStyle.Top;
            TableLayoutPanel layout = new TableLayoutPanel();
            layout.Dock = DockStyle.Fill;
            layout.ColumnCount = 3;
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 115));
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 85));
            Label label = new Label();
            label.Text = title;
            label.Dock = DockStyle.Fill;
            label.TextAlign = ContentAlignment.MiddleLeft;
            bar = new ProgressBar();
            bar.Name = name + "Progress";
            bar.Maximum = 10000;
            bar.Dock = DockStyle.Fill;
            bar.Margin = new Padding(3, 10, 3, 10);
            value = new Label();
            value.Name = name + "Value";
            value.Dock = DockStyle.Fill;
            value.TextAlign = ContentAlignment.MiddleRight;
            layout.Controls.Add(label, 0, 0);
            layout.Controls.Add(bar, 1, 0);
            layout.Controls.Add(value, 2, 0);
            Controls.Add(layout);
            ClearUsage();
        }

        public void SetUsage(decimal percent)
        {
            bar.Value = decimal.ToInt32(percent * 100M);
            bar.Enabled = true;
            value.Text = percent.ToString("F2", CultureInfo.InvariantCulture) + "%";
        }

        public void ClearUsage()
        {
            bar.Value = 0;
            bar.Enabled = false;
            value.Text = "--";
        }
    }

    internal sealed class MainForm : Form
    {
        private const int MaximumQueuedLines = 1024;
        private const int MaximumLogCharacters = 65536;
        private readonly bool demo;
        private readonly ComboBox ports = new ComboBox();
        private readonly ComboBox bauds = new ComboBox();
        private readonly Button refresh = new Button();
        private readonly Button connect = new Button();
        private readonly Button disconnect = new Button();
        private readonly Label status = new Label();
        private readonly Label lastReport = new Label();
        private readonly Label warning = new Label();
        private readonly UsageRow cpu = new UsageRow("Cpu", "CPU");
        private readonly UsageRow idle = new UsageRow("Idle", "Idle");
        private readonly TableLayoutPanel threads = new TableLayoutPanel();
        private readonly List<UsageRow> threadRows = new List<UsageRow>();
        private readonly TextBox log = new TextBox();
        private readonly ProfilerParser parser = new ProfilerParser();
        private readonly Queue<string> inbox = new Queue<string>();
        private readonly object inboxLock = new object();
        private readonly Stopwatch reportAge = new Stopwatch();
        private readonly Timer timer = new Timer();
        private readonly Timer demoTimer = new Timer();
        private SerialReceiver receiver;
        private Exception receiveFailure;
        private long droppedLines;
        private long reportCount;
        private int demoTick;
        private bool busy;
        private bool closePending;
        private string connectionDescription;

        public MainForm(bool demo)
        {
            this.demo = demo;
            Text = "MinepyonRT Profiler Monitor" + (demo ? " [DEMO]" : "");
            ClientSize = new Size(960, 760);
            MinimumSize = new Size(760, 600);
            StartPosition = FormStartPosition.CenterScreen;
            Font = new Font("Segoe UI", 10F);
            AutoScaleMode = AutoScaleMode.Dpi;
            BuildLayout();
            refresh.Click += delegate { RefreshPorts(); };
            connect.Click += async delegate { await ConnectAsync(); };
            disconnect.Click += async delegate { await DisconnectAsync(); };
            FormClosing += OnClosing;
            FormClosed += delegate { timer.Dispose(); demoTimer.Dispose(); };
            timer.Interval = 100;
            timer.Tick += delegate { ProcessInbox(); };
            timer.Start();
            demoTimer.Interval = 1000;
            demoTimer.Tick += delegate { QueueDemoReport(); };
            if (demo)
            {
                connectionDescription = "DEMO - no serial port is open";
                QueueDemoReport();
                demoTimer.Start();
            }
            else
            {
                RefreshPorts();
            }
            UpdateControls();
        }

        private void BuildLayout()
        {
            TableLayoutPanel layout = new TableLayoutPanel();
            layout.Dock = DockStyle.Fill;
            layout.Padding = new Padding(16);
            layout.ColumnCount = 1;
            layout.RowCount = 8;
            layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 42));
            layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 30));
            layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 88));
            layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 28));
            layout.RowStyles.Add(new RowStyle(SizeType.Percent, 55));
            layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 24));
            layout.RowStyles.Add(new RowStyle(SizeType.Percent, 45));
            layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 28));
            FlowLayoutPanel toolbar = new FlowLayoutPanel();
            toolbar.Dock = DockStyle.Fill;
            toolbar.WrapContents = false;
            ports.DropDownStyle = ComboBoxStyle.DropDownList;
            ports.Width = 105;
            bauds.DropDownStyle = ComboBoxStyle.DropDownList;
            bauds.Width = 125;
            bauds.Items.AddRange(new object[] { 115200, 460800, 921600, 1000000, 3000000 });
            bauds.SelectedItem = 3000000;
            refresh.Text = "Refresh";
            connect.Text = "Connect";
            disconnect.Text = "Disconnect";
            refresh.AutoSize = connect.AutoSize = disconnect.AutoSize = true;
            toolbar.Controls.Add(new Label { Text = "COM port", AutoSize = true, Padding = new Padding(0, 7, 0, 0) });
            toolbar.Controls.Add(ports);
            toolbar.Controls.Add(new Label { Text = "Baud", AutoSize = true, Padding = new Padding(8, 7, 0, 0) });
            toolbar.Controls.Add(bauds);
            toolbar.Controls.Add(refresh);
            toolbar.Controls.Add(connect);
            toolbar.Controls.Add(disconnect);
            status.Dock = lastReport.Dock = warning.Dock = DockStyle.Fill;
            status.TextAlign = lastReport.TextAlign = warning.TextAlign = ContentAlignment.MiddleLeft;
            warning.ForeColor = Color.DarkRed;
            lastReport.Text = "Last report: --";
            Panel summary = new Panel { Dock = DockStyle.Fill };
            summary.Controls.Add(idle);
            summary.Controls.Add(cpu);
            cpu.BringToFront();
            threads.Dock = DockStyle.Top;
            threads.AutoSize = true;
            threads.ColumnCount = 1;
            threads.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            Panel threadScroll = new Panel { Dock = DockStyle.Fill, AutoScroll = true };
            threadScroll.Controls.Add(threads);
            GroupBox group = new GroupBox { Text = "Thread usage (creation-order IDs)", Dock = DockStyle.Fill };
            group.Controls.Add(threadScroll);
            log.Name = "RawLog";
            log.Multiline = true;
            log.ReadOnly = true;
            log.WordWrap = false;
            log.ScrollBars = ScrollBars.Both;
            log.Dock = DockStyle.Fill;
            log.Font = new Font("Consolas", 9F);
            layout.Controls.Add(toolbar, 0, 0);
            layout.Controls.Add(status, 0, 1);
            layout.Controls.Add(summary, 0, 2);
            layout.Controls.Add(lastReport, 0, 3);
            layout.Controls.Add(group, 0, 4);
            layout.Controls.Add(new Label { Text = "Raw serial log (bounded)", Dock = DockStyle.Fill }, 0, 5);
            layout.Controls.Add(log, 0, 6);
            layout.Controls.Add(warning, 0, 7);
            Controls.Add(layout);
        }

        private void RefreshPorts()
        {
            string previous = ports.SelectedItem as string;
            string[] names = SerialPort.GetPortNames();
            Array.Sort(names, StringComparer.OrdinalIgnoreCase);
            ports.Items.Clear();
            ports.Items.AddRange(names);
            if (previous != null && ports.Items.Contains(previous))
            {
                ports.SelectedItem = previous;
            }
            else if (names.Length != 0)
            {
                ports.SelectedIndex = 0;
            }
            UpdateControls();
        }

        private void UpdateControls()
        {
            bool available = receiver == null && !busy && !demo;
            ports.Enabled = bauds.Enabled = refresh.Enabled = available;
            connect.Enabled = available && ports.SelectedItem != null;
            disconnect.Enabled = receiver != null && !busy;
            if (!busy)
            {
                status.Text = receiver != null || demo
                    ? connectionDescription : "Disconnected - select a COM port (8N1, no flow control).";
            }
        }

        private async Task ConnectAsync()
        {
            busy = true;
            status.Text = "Connecting...";
            UpdateControls();
            string name = (string)ports.SelectedItem;
            int baud = (int)bauds.SelectedItem;
            try
            {
                SerialReceiver opened = await Task.Run(delegate { return SerialReceiver.Open(name, baud); });
                receiver = opened;
                ResetSession();
                connectionDescription = name + " | " + baud.ToString(CultureInfo.InvariantCulture) + " bps | 8N1";
                receiver.Start(QueueLine, QueueWarning, QueueFailure);
            }
            catch (IOException error) { ShowError(error); }
            catch (UnauthorizedAccessException error) { ShowError(error); }
            catch (ArgumentException error) { ShowError(error); }
            catch (InvalidOperationException error) { ShowError(error); }
            finally
            {
                busy = false;
                UpdateControls();
                if (closePending) Close();
            }
        }

        private async Task DisconnectAsync()
        {
            SerialReceiver closing = receiver;
            busy = true;
            status.Text = "Disconnecting...";
            UpdateControls();
            try
            {
                if (closing != null)
                {
                    await closing.StopAsync();
                }
            }
            catch (IOException error) { ShowError(error); }
            catch (UnauthorizedAccessException error) { ShowError(error); }
            catch (InvalidOperationException error) { ShowError(error); }
            finally
            {
                receiver = null;
                busy = false;
                parser.Reset();
                cpu.ClearUsage();
                idle.ClearUsage();
                foreach (UsageRow row in threadRows) row.ClearUsage();
                lock (inboxLock) { inbox.Clear(); receiveFailure = null; droppedLines = 0; }
                UpdateControls();
                if (closePending) Close();
            }
        }

        private async void OnClosing(object sender, FormClosingEventArgs e)
        {
            if (busy)
            {
                closePending = true;
                e.Cancel = true;
                return;
            }
            if (receiver != null)
            {
                closePending = true;
                e.Cancel = true;
                await DisconnectAsync();
            }
        }

        private void ResetSession()
        {
            parser.Reset();
            reportAge.Reset();
            reportCount = 0;
            lastReport.Text = "Last report: --";
            warning.Text = "";
            cpu.ClearUsage();
            idle.ClearUsage();
            foreach (UsageRow row in threadRows) row.ClearUsage();
            lock (inboxLock) { inbox.Clear(); receiveFailure = null; droppedLines = 0; }
        }

        internal void QueueLine(string line)
        {
            lock (inboxLock)
            {
                if (inbox.Count == MaximumQueuedLines)
                {
                    inbox.Dequeue();
                    droppedLines++;
                }
                inbox.Enqueue(line);
            }
        }

        private void QueueWarning(string message)
        {
            QueueLine("[warning] " + message);
        }

        private void QueueFailure(Exception error)
        {
            lock (inboxLock) { receiveFailure = error; }
        }

        internal void ProcessInbox()
        {
            Exception failure;
            long dropped;
            string[] lines;
            lock (inboxLock)
            {
                failure = receiveFailure;
                receiveFailure = null;
                dropped = droppedLines;
                droppedLines = 0;
                lines = inbox.ToArray();
                inbox.Clear();
            }
            if (dropped != 0)
            {
                parser.Reset();
                warning.Text = "Receive backlog: " + dropped + " lines dropped; resynchronizing.";
                AppendLog("[warning] " + warning.Text + Environment.NewLine);
            }
            StringBuilder received = new StringBuilder();
            foreach (string line in lines)
            {
                received.AppendLine(line);
                if (line.StartsWith("[warning]", StringComparison.Ordinal))
                {
                    parser.Reset();
                    warning.Text = line;
                }
                ProfilerReport report = parser.PushLine(line);
                if (report != null) ApplyReport(report);
            }
            AppendLog(received.ToString());
            if ((receiver != null || demo) && !busy)
            {
                status.Text = connectionDescription + (reportAge.IsRunning
                    ? (reportAge.ElapsedMilliseconds > 3000
                        ? " | STALE: " + (reportAge.ElapsedMilliseconds / 1000) + " s without a complete report"
                        : " | Receiving")
                    : " | Waiting for a complete report...");
            }
            if (failure != null)
            {
                ShowError(failure);
                disconnect.PerformClick();
            }
        }

        private void ApplyReport(ProfilerReport report)
        {
            if (threadRows.Count != report.Threads.Count)
            {
                threads.SuspendLayout();
                foreach (UsageRow row in threadRows) row.Dispose();
                threads.Controls.Clear();
                threads.RowStyles.Clear();
                threadRows.Clear();
                threads.RowCount = report.Threads.Count;
                foreach (ThreadUsage thread in report.Threads)
                {
                    string name = "Thread" + thread.Index.ToString("D2", CultureInfo.InvariantCulture);
                    UsageRow row = new UsageRow(name, name);
                    row.Dock = DockStyle.Fill;
                    threadRows.Add(row);
                    threads.RowStyles.Add(new RowStyle(SizeType.Absolute, 40));
                    threads.Controls.Add(row, 0, thread.Index);
                }
                threads.ResumeLayout();
            }
            for (int i = 0; i < threadRows.Count; i++)
            {
                threadRows[i].SetUsage(report.Threads[i].Percent);
            }
            cpu.SetUsage(report.Cpu);
            idle.SetUsage(report.Idle);
            reportAge.Restart();
            reportCount++;
            lastReport.Text = "Last report: " + DateTime.Now.ToString("HH:mm:ss", CultureInfo.InvariantCulture)
                + " | Reports: " + reportCount + " | Tick-sampled usage; not an ISR-time measurement";
        }

        private void AppendLog(string text)
        {
            if (text.Length == 0) return;
            string combined = log.Text + text;
            if (combined.Length > MaximumLogCharacters)
            {
                combined = combined.Substring(combined.Length - MaximumLogCharacters);
            }
            log.Text = combined;
            log.SelectionStart = log.TextLength;
            log.ScrollToCaret();
        }

        private void ShowError(Exception error)
        {
            warning.Text = error.Message;
            AppendLog("[error] " + error.Message + Environment.NewLine);
        }

        private void QueueDemoReport()
        {
            demoTick++;
            decimal first = 5M + demoTick % 20;
            decimal second = 10M + demoTick % 30;
            QueueLine("Thread00: " + first.ToString("F2", CultureInfo.InvariantCulture) + "%");
            QueueLine("Thread01: " + second.ToString("F2", CultureInfo.InvariantCulture) + "%");
            QueueLine("Idle: " + (100M - first - second).ToString("F2", CultureInfo.InvariantCulture) + "%");
            QueueLine("CPU: " + (first + second).ToString("F2", CultureInfo.InvariantCulture) + "%");
        }
    }
}
