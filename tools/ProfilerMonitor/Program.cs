using System;
using System.Windows.Forms;

namespace MinepyonRT.ProfilerMonitor
{
    internal static class Program
    {
        [STAThread]
        private static int Main(string[] args)
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            if (args.Length > 1 || (args.Length == 1 && args[0] != "--demo"))
            {
                MessageBox.Show("Usage: ProfilerMonitor.exe [--demo]", "Profiler Monitor",
                    MessageBoxButtons.OK, MessageBoxIcon.Error);
                return 2;
            }
            Application.Run(new MainForm(args.Length == 1));
            return 0;
        }
    }
}
