using System;
using System.IO;
using System.IO.Ports;
using System.Threading.Tasks;

namespace MinepyonRT.ProfilerMonitor
{
    internal sealed class SerialReceiver
    {
        private readonly SerialPort port;
        private volatile bool stopping;
        private Task reader;

        private SerialReceiver(SerialPort port)
        {
            this.port = port;
        }

        public static SerialReceiver Open(string name, int baud)
        {
            SerialPort port = new SerialPort(name, baud, Parity.None, 8, StopBits.One);
            port.Handshake = Handshake.None;
            port.DtrEnable = false;
            port.RtsEnable = false;
            port.ReadTimeout = 200;
            SerialReceiver receiver = new SerialReceiver(port);
            bool opened = false;
            try
            {
                port.Open();
                opened = true;
                return receiver;
            }
            finally
            {
                if (!opened) port.Dispose();
            }
        }

        public void Start(Action<string> line, Action<string> warning, Action<Exception> failed)
        {
            if (reader != null)
            {
                throw new InvalidOperationException("The serial reader has already started.");
            }
            reader = Task.Run(delegate
            {
                byte[] buffer = new byte[1024];
                SerialLineFramer framer = new SerialLineFramer();
                try
                {
                    while (!stopping)
                    {
                        int count;
                        try
                        {
                            count = port.Read(buffer, 0, buffer.Length);
                        }
                        catch (TimeoutException)
                        {
                            continue;
                        }
                        framer.Feed(buffer, count, line, warning);
                    }
                }
                catch (IOException error)
                {
                    if (!stopping) failed(error);
                }
                catch (UnauthorizedAccessException error)
                {
                    if (!stopping) failed(error);
                }
                catch (InvalidOperationException error)
                {
                    if (!stopping) failed(error);
                }
            });
        }

        public async Task StopAsync()
        {
            stopping = true;
            try
            {
                if (reader != null)
                {
                    await reader.ConfigureAwait(false);
                }
            }
            finally
            {
                port.Dispose();
            }
        }
    }
}
