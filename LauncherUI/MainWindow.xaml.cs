using System.IO;
using System.Windows;
using System.Windows.Controls.Primitives;
using System.Windows.Input;

namespace LauncherUI
{
    public partial class MainWindow : Window
    {
        private readonly IPCClient _ipc = new IPCClient("SirBranteTrainer");
        private bool _connected = false;
        private CancellationTokenSource? _injectCts;

        // DLL path: same folder as the Launcher executable
        private static readonly string DllPath = Path.Combine(
            Path.GetDirectoryName(Environment.ProcessPath) ?? AppDomain.CurrentDomain.BaseDirectory, "SirBranteCore.dll");



        private readonly System.Windows.Threading.DispatcherTimer _pollTimer;

        private readonly ViewModels.MainViewModel _viewModel = new();

        public MainWindow()
        {
            InitializeComponent();
            DataContext = _viewModel;
            _ipc.OnMessageReceived += Ipc_OnMessageReceived;
            _pollTimer = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
            _pollTimer.Tick += async (s, e) =>
            {
                if (_connected) await _ipc.SendCommandAsync("{\"action\":\"get_stats\"}");
            };
        }

        private void Ipc_OnMessageReceived(string msg)
        {
            if (msg.Contains("\"action\":\"stats_update\""))
            {
                Dispatcher.Invoke(() =>
                {
                    // Let ViewModel update all regular stats via standard JSON parsing
                    _viewModel.UpdateStatsFromJson(msg);

                    // Relation is still manually handled because it has custom UI elements
                    try
                    {
                        var json = System.Text.Json.JsonDocument.Parse(msg);
                        if (json.RootElement.TryGetProperty("relation", out var prop))
                        {
                            if (!txtRelation.IsFocused) txtRelation.Text = prop.GetInt32().ToString();
                        }
                    }
                    catch (System.Text.Json.JsonException) { }
                });
            }
        }

        private void TitleBar_MouseLeftButtonDown(object sender, MouseButtonEventArgs e) => DragMove();
        private void BtnClose_Click(object sender, RoutedEventArgs e) => Environment.Exit(0);

        private void ResetUIState()
        {
            btnConnect.IsEnabled = true;
            btnConnect.Content = "⚡  CONNECT";
            _connected = false;
            _pollTimer?.Stop();
            SetStatus("● UNLOADED", System.Windows.Media.Brushes.Gray);
        }

        private async void BtnConnect_Click(object sender, RoutedEventArgs e)
        {
            if (_connected) return;

            btnConnect.IsEnabled = false;
            _injectCts = new CancellationTokenSource();

            var progress = new Progress<string>(msg =>
            {
                lblStatus.Text = $"● {msg}";
                lblStatus.Foreground = System.Windows.Media.Brushes.Gold;
            });

            // Step 1: Inject DLL
            var result = await Injector.WaitAndInjectAsync(DllPath, progress, _injectCts.Token);

            if (result.Result != Injector.InjectResult.Ok)
            {
                SetStatus($"✖ {result.Message}", System.Windows.Media.Brushes.OrangeRed);
                btnConnect.IsEnabled = true;
                btnConnect.Content = "⚡  RETRY";
                return;
            }

            SetStatus("Connecting to pipe...", System.Windows.Media.Brushes.Gold);

            const int maxRetries = 15;
            for (int i = 0; i < maxRetries; i++)
            {
                await Task.Delay(500, _injectCts.Token);
                _connected = await _ipc.ConnectAsync(timeout: 800);
                if (_connected) break;
                SetStatus($"Waiting for DLL... ({i + 1}/{maxRetries})", System.Windows.Media.Brushes.Gold);
            }
            if (_connected)
            {
                SetStatus("● CONNECTED", System.Windows.Media.Brushes.LightGreen);
                btnConnect.Content = "✔  CONNECTED";
                _pollTimer.Start();
            }
            else
            {
                SetStatus("● PIPE TIMEOUT - retry", System.Windows.Media.Brushes.OrangeRed);
                btnConnect.IsEnabled = true;
                btnConnect.Content = "⚡  RETRY CONNECT";
                _connected = false;
                _pollTimer.Stop();
            }
        }

        private async void Cheat_Changed(object sender, RoutedEventArgs e)
        {
            if (!_connected) return;
            var tog = (ToggleButton)sender;

            if (tog.Name == "togMaxRelation")
            {
                bool maxRelVal = tog.IsChecked == true;
                await _ipc.SendCommandAsync(
                    $"{{\"action\":\"set_cheat\",\"cheat\":\"max_relation\",\"value\":{(maxRelVal ? "true" : "false")}}}");
                return;
            }

            if (tog.DataContext is Models.StatItem statItem && !string.IsNullOrEmpty(statItem.CheatId))
            {
                bool val = tog.IsChecked == true;
                await _ipc.SendCommandAsync(
                    $"{{\"action\":\"set_cheat\",\"cheat\":\"{statItem.CheatId}\",\"value\":{(val ? "true" : "false")}}}");
            }
        }

        private async void TextBox_KeyDown(object sender, KeyEventArgs e)
        {
            if (e.Key == Key.Enter)
            {
                var txt = (System.Windows.Controls.TextBox)sender;
                await SendStatUpdate(txt);
                Keyboard.ClearFocus();
            }
        }

        private async void TextBox_LostFocus(object sender, RoutedEventArgs e)
        {
            var txt = (System.Windows.Controls.TextBox)sender;
            await SendStatUpdate(txt);
        }

        private async Task SendStatUpdate(System.Windows.Controls.TextBox txt)
        {
            if (!_connected) return;
            if (!int.TryParse(txt.Text, out int val)) return;

            if (txt.Name == "txtRelation")
            {
                await _ipc.SendCommandAsync($"{{\"action\":\"set_relation\",\"value\":{val}}}");
            }
            else if (txt.DataContext is Models.StatItem statItem)
            {
                await _ipc.SendCommandAsync($"{{\"action\":\"set_stat\",\"stat\":\"{statItem.Id}\",\"value\":{val}}}");
            }
        }

        private void StatValue_GotKeyboardFocus(object sender, KeyboardFocusChangedEventArgs e)
        {
            if (sender is TextBox tb) tb.SelectAll();
        }

        private void TextBox_PreviewMouseDown(object sender, MouseButtonEventArgs e)
        {
            var txt = (System.Windows.Controls.TextBox)sender;
            if (!txt.IsKeyboardFocusWithin)
            {
                e.Handled = true;
                txt.Focus();
            }
        }

        private async void BtnUnload_Click(object sender, RoutedEventArgs e)
        {
            _pollTimer?.Stop();
            _injectCts?.Cancel();
            if (_connected)
            {
                await _ipc.SendCommandAsync("{\"action\":\"unload\"}");
                await Task.Delay(200);
            }
            _ipc.Disconnect();
            ResetUIState();
        }

        protected override void OnClosed(EventArgs e)
        {
            _pollTimer?.Stop();
            _injectCts?.Cancel();
            if (_connected)
            {
                _ipc.SendCommand("UNLOAD");
                System.Threading.Thread.Sleep(50);
            }
            _ipc.Disconnect();
            base.OnClosed(e);
            Environment.Exit(0);
        }

        private void SetStatus(string text, System.Windows.Media.Brush color)
        {
            lblStatus.Text = text;
            lblStatus.Foreground = color;
        }

        private void Hyperlink_RequestNavigate(object sender, System.Windows.Navigation.RequestNavigateEventArgs e)
        {
            System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo
            {
                FileName = e.Uri.AbsoluteUri,
                UseShellExecute = true
            });
            e.Handled = true;
        }
    }
}