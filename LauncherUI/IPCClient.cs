using System;
using System.IO.Pipes;
using System.Threading.Tasks;
using System.Diagnostics;
using System.Text;

namespace LauncherUI
{
    public class IPCClient
    {
        private readonly string pipeName;
        private NamedPipeClientStream? pipeClient;

        public IPCClient(string pipeName = "SirBranteTrainer")
        {
            this.pipeName = pipeName;
        }

        public event Action<string>? OnMessageReceived;

        public async Task<bool> ConnectAsync(int timeout = 5000)
        {
            try
            {
                pipeClient?.Dispose();
                pipeClient = new NamedPipeClientStream(".", pipeName, PipeDirection.InOut, PipeOptions.Asynchronous);
                await pipeClient.ConnectAsync(timeout);
                Debug.WriteLine("[IPC] Connected.");
                
                // Start background reader
                _ = Task.Run(ReadLoop);
                
                return true;
            }
            catch
            {
                pipeClient?.Dispose();
                pipeClient = null;
                return false;
            }
        }

        public async Task SendCommandAsync(string jsonPayload)
        {
            if (pipeClient == null || !pipeClient.IsConnected)
            {
                Debug.WriteLine("[IPC Client] Cannot send command, pipe is not connected.");
                return;
            }

            try
            {
                // Convert JSON to a single byte array block to match C++ PIPE_TYPE_MESSAGE
                byte[] data = Encoding.UTF8.GetBytes(jsonPayload);
                await pipeClient.WriteAsync(data, 0, data.Length);
                await pipeClient.FlushAsync();
                
                Debug.WriteLine($"[IPC Client] Sent: {jsonPayload}");
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"[IPC Client] Failed to send command: {ex.Message}");
            }
        }

        public void Disconnect()
        {
            pipeClient?.Dispose();
            Debug.WriteLine("[IPC Client] Disconnected.");
        }

        private async Task ReadLoop()
        {
            var buffer = new byte[1024 * 64];
            while (pipeClient != null && pipeClient.IsConnected)
            {
                try
                {
                    int read = await pipeClient.ReadAsync(buffer, 0, buffer.Length);
                    if (read > 0)
                    {
                        string msg = Encoding.UTF8.GetString(buffer, 0, read);
                        OnMessageReceived?.Invoke(msg);
                    }
                    else
                    {
                        break;
                    }
                }
                catch
                {
                    break;
                }
            }
        }
    }
}
