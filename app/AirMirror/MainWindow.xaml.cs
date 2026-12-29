using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Threading;

namespace AirMirror;

public partial class MainWindow : Window
{
    private enum State { Off, Starting, Waiting, Connecting, Mirroring }

    private readonly Settings _settings = Settings.Load();
    private readonly Receiver _receiver = new();
    private readonly DispatcherTimer _pinTimer = new() { Interval = TimeSpan.FromSeconds(90) };
    private State _state = State.Off;
    private string _client = "iPhone";
    private readonly DispatcherTimer _noticeTimer = new() { Interval = TimeSpan.FromSeconds(8) };
    private readonly DispatcherTimer _recordTimer = new() { Interval = TimeSpan.FromMilliseconds(500) };
    private readonly DispatcherTimer _statsTimer = new() { Interval = TimeSpan.FromSeconds(2.5) };
    private DateTime? _recordingSince;
    private int _width, _height;
    private bool _sizeChecked;
    private string? _savedFile;
    private bool _fullScreen, _closing;
    private WindowState _stateBeforeFull;

    public MainWindow()
    {
        InitializeComponent();
        FastMode.IsChecked = !_settings.Smooth;
        SmoothMode.IsChecked = _settings.Smooth;
        Video.DoubleClicked += ToggleFullScreen;
        _receiver.Event += (name, args) => Dispatcher.BeginInvoke(() => OnReceiverEvent(name, args));
        _receiver.Crashed += log => Dispatcher.BeginInvoke(() => OnCrashed(log));
        _pinTimer.Tick += (_, _) => ShowPin(null);
        _noticeTimer.Tick += (_, _) => ShowNotice(null);
        _statsTimer.Tick += (_, _) => ShowStats(0); // a still iPhone screen sends no frames
        _recordTimer.Tick += (_, _) => ShowRecordingTime();
        Loaded += async (_, _) => await TurnOnAsync();
        SetState(State.Off);
    }

    private async Task TurnOnAsync()
    {
        SetState(State.Starting);
        try { await _receiver.StartAsync(Video.Handle, _settings); }
        catch (Exception e)
        {
            SetState(State.Off);
            ShowHint("Không bật được bộ nhận: " + e.Message);
        }
    }

    private async Task TurnOffAsync()
    {
        SetState(State.Off);
        await _receiver.StopAsync();
    }

    /// <summary>Applies settings the receiver only reads when it starts.</summary>
    private async Task RestartAsync(string what)
    {
        if (_state == State.Off) return;
        bool wasMirroring = _state == State.Mirroring;
        await TurnOnAsync();
        if (wasMirroring && _state != State.Off) ShowHint(what + " Hãy nối lại từ iPhone.");
    }

    private void OnReceiverEvent(string name, string args)
    {
        if (_state == State.Off) return;
        switch (name)
        {
            case "ready":
                if (_state == State.Starting) SetState(State.Waiting);
                break;
            case "client":
                int split = args.LastIndexOf('|');
                _client = split > 0 ? args[..split] : args;
                if (_state != State.Mirroring) SetState(State.Connecting);
                break;
            case "pin":
                ShowPin(args);
                break;
            case "video":
                ShowPin(null);
                ShowHint(null);
                SetState(State.Mirroring);
                ShowStats(0);
                Video.FitChild();
                break;
            case "stats":
                OnStats(args.Split('|'));
                break;
            case "snapshot":
                ShowNotice("Đã lưu ảnh", args);
                break;
            case "recording":
                if (_recordingSince is null) SetRecording(true);
                break;
            case "recorded":
                ShowNotice("Đã lưu video", args);
                break;
            case "capture-error":
                if (args == "encoder") SetRecording(false);
                ShowNotice(args == "no picture" ? "Chưa có hình để lưu. Hãy thử lại."
                    : $"Không lưu được vào {_settings.SaveFolder}. Hãy kiểm tra ổ đĩa và thư mục lưu. ({args})");
                break;
            case "stopped":
            case "disconnected":
                if (_state is State.Mirroring or State.Connecting) SetState(State.Waiting);
                break;
        }
    }

    private void OnStats(string[] values)
    {
        if (_state != State.Mirroring || values.Length != 3 || !int.TryParse(values[0], out _width)
            || !int.TryParse(values[1], out _height) || !int.TryParse(values[2], out int fps)) return;
        ShowStats(fps);
        _statsTimer.Start();
        if (fps == 0 || _sizeChecked) return;
        _sizeChecked = true;
        int received = Math.Max(_height, _width * 9 / 16);
        if (received < _settings.Resolution * 0.95)
            ShowNotice($"iPhone chỉ gửi hình {_width}×{_height}, thấp hơn mức {_settings.Resolution}p bạn chọn.");
    }

    private void ShowStats(int fps)
    {
        _statsTimer.Stop();
        if (_state == State.Mirroring && _width > 0)
            StatusText.Text = $"Đang chiếu {_client}  ·  {_width}×{_height}" + (fps > 0 ? $"  ·  {fps} FPS" : "");
    }

    private void OnCrashed(string log)
    {
        SetState(State.Off);
        ShowHint("Bộ nhận đã dừng đột ngột. Hãy bật lại.\n\n" + log);
    }

    private void SetState(State state)
    {
        _state = state;
        PowerSwitch.IsChecked = state != State.Off;
        bool mirroring = state == State.Mirroring;
        if (!mirroring && _fullScreen) ToggleFullScreen();
        FullButton.IsEnabled = ShotButton.IsEnabled = RecordButton.IsEnabled = mirroring;
        if (!mirroring)
        {
            _statsTimer.Stop();
            _width = _height = 0;
            _sizeChecked = false;
        }
        if (!mirroring) SetRecording(false); // the receiver completes the file by itself
        // a native window always covers WPF content, so only one of the two is visible
        Video.Visibility = mirroring ? Visibility.Visible : Visibility.Hidden;
        Waiting.Visibility = mirroring ? Visibility.Collapsed : Visibility.Visible;
        if (state is State.Off or State.Starting) { ShowPin(null); ShowHint(null); }

        (string color, string text) = state switch
        {
            State.Starting => ("#FFFBBF24", "Đang bật..."),
            State.Waiting => ("#FFFBBF24", "Đang chờ iPhone"),
            State.Connecting => ("#FFFBBF24", $"Đang nối với {_client}..."),
            State.Mirroring => ("#FF22C55E", $"Đang chiếu {_client}"),
            _ => ("#FF6B7280", "Đang tắt"),
        };
        Dot.Fill = new SolidColorBrush((Color)ColorConverter.ConvertFromString(color));
        StatusText.Text = text;
        if (state == State.Off)
        {
            GuideTitle.Text = "AirMirror đang tắt";
            GuideText.Text = "Bật \"Nhận hình\" ở góc trên để iPhone tìm thấy máy tính này.";
        }
        else
        {
            GuideTitle.Text = "Chiếu màn hình iPhone lên đây";
            GuideText.Text = "1.  Nối iPhone vào cùng mạng Wi-Fi với máy tính\n" +
                             "2.  Mở Trung tâm điều khiển trên iPhone\n" +
                             "3.  Bấm Phản chiếu màn hình (Screen Mirroring)\n" +
                             $"4.  Chọn \"{_settings.Name}\"";
        }
        // keep the PC screen on while mirroring
        SetThreadExecutionState(mirroring ? 0x80000003 : 0x80000000);
    }

    private void ShowPin(string? pin)
    {
        _pinTimer.Stop();
        PinPanel.Visibility = pin is null ? Visibility.Collapsed : Visibility.Visible;
        GuidePanel.Visibility = pin is null ? Visibility.Visible : Visibility.Collapsed;
        PinText.Text = pin ?? "";
        if (pin is not null) _pinTimer.Start();
    }

    private void ShowHint(string? text)
    {
        Hint.Text = text ?? "";
        Hint.Visibility = text is null ? Visibility.Collapsed : Visibility.Visible;
    }

    private void ShowNotice(string? text, string? savedFile = null)
    {
        _noticeTimer.Stop();
        _savedFile = savedFile?.Replace('/', '\\');
        NoticeText.Text = savedFile is null ? text ?? "" : $"{text}: {System.IO.Path.GetFileName(_savedFile)}";
        OpenFolderButton.Visibility = savedFile is null ? Visibility.Collapsed : Visibility.Visible;
        Notice.Visibility = text is null || _fullScreen ? Visibility.Collapsed : Visibility.Visible;
        if (text is not null) _noticeTimer.Start();
    }

    private void SetRecording(bool on)
    {
        _recordingSince = on ? DateTime.UtcNow : null;
        _recordTimer.IsEnabled = on;
        ShowRecordingTime();
    }

    private void ShowRecordingTime()
    {
        var time = DateTime.UtcNow - _recordingSince;
        RecordText.Text = time is null ? "Quay" : $"Dừng {(int)time.Value.TotalMinutes:00}:{time.Value.Seconds:00}";
        System.Windows.Automation.AutomationProperties.SetName(RecordButton, time is null ? "Quay" : "Dừng quay");
    }

    private void Shot_Click(object sender, RoutedEventArgs e) => TakeSnapshot();
    private void Record_Click(object sender, RoutedEventArgs e) => ToggleRecording();

    private void TakeSnapshot()
    {
        if (_state == State.Mirroring && NewFile() is string file) _receiver.TakeSnapshot(file + ".png");
    }

    private void ToggleRecording()
    {
        if (_recordingSince is not null)
        {
            _receiver.StopRecording();
            SetRecording(false);
        }
        else if (_state == State.Mirroring && NewFile() is string file) _receiver.StartRecording(file);
    }

    private string? NewFile()
    {
        try { return _settings.NewFileBase(); }
        catch (Exception e) when (e is System.IO.IOException or UnauthorizedAccessException or ArgumentException or NotSupportedException)
        {
            ShowNotice($"Không dùng được thư mục lưu {_settings.SaveFolder}: {e.Message}");
            return null;
        }
    }

    private void OpenFolder_Click(object sender, RoutedEventArgs e)
    {
        if (_savedFile is not null) System.Diagnostics.Process.Start("explorer.exe", $"/select,\"{_savedFile}\"");
    }

    private async void PowerSwitch_Click(object sender, RoutedEventArgs e)
    {
        PowerSwitch.IsEnabled = false;
        if (PowerSwitch.IsChecked == true) await TurnOnAsync(); else await TurnOffAsync();
        PowerSwitch.IsEnabled = true;
    }

    private async void Mode_Checked(object sender, RoutedEventArgs e)
    {
        bool smooth = SmoothMode.IsChecked == true;
        if (smooth == _settings.Smooth) return;
        _settings.Smooth = smooth;
        SaveSettings();
        await RestartAsync($"Đã đổi sang mức {(smooth ? "Mượt" : "Nhanh")}.");
    }

    private async void Settings_Click(object sender, RoutedEventArgs e)
    {
        var dialog = new SettingsWindow(_settings) { Owner = this };
        if (dialog.ShowDialog() != true) return;
        SaveSettings();
        if (!dialog.NeedsRestart) return;
        if (_state == State.Off) SetState(State.Off);
        await RestartAsync("Đã lưu cài đặt.");
    }

    private void SaveSettings()
    {
        try { _settings.Save(); }
        catch (Exception e) when (e is System.IO.IOException or UnauthorizedAccessException)
        {
            MessageBox.Show(this, "Không lưu được cài đặt: " + e.Message, "AirMirror");
        }
    }

    private void Full_Click(object sender, RoutedEventArgs e) => ToggleFullScreen();

    private void ToggleFullScreen()
    {
        if (!_fullScreen && _state != State.Mirroring) return;
        _fullScreen = !_fullScreen;
        TopBar.Visibility = BottomBar.Visibility = _fullScreen ? Visibility.Collapsed : Visibility.Visible;
        if (_fullScreen)
        {
            Notice.Visibility = Visibility.Collapsed;
            _stateBeforeFull = WindowState;
            WindowState = WindowState.Normal; // otherwise an already maximized window keeps the taskbar
            WindowStyle = WindowStyle.None;
            ResizeMode = ResizeMode.NoResize;
            WindowState = WindowState.Maximized;
        }
        else
        {
            WindowStyle = WindowStyle.SingleBorderWindow;
            ResizeMode = ResizeMode.CanResize;
            WindowState = _stateBeforeFull;
        }
    }

    protected override void OnPreviewKeyDown(KeyEventArgs e)
    {
        if (e.Key == Key.F11 || (e.Key == Key.Escape && _fullScreen))
        {
            ToggleFullScreen();
            e.Handled = true;
        }
        if (e.Key is Key.F8 or Key.F9 && !e.IsRepeat)
        {
            if (e.Key == Key.F8) TakeSnapshot(); else ToggleRecording();
            e.Handled = true;
        }
        base.OnPreviewKeyDown(e);
    }

    protected override async void OnClosing(CancelEventArgs e)
    {
        base.OnClosing(e);
        if (_closing) return;
        // stop the receiver first, so that the iPhone sees it go away
        e.Cancel = true;
        _closing = true;
        Hide();
        await _receiver.StopAsync();
        Application.Current.Shutdown();
    }

    [DllImport("kernel32.dll")]
    private static extern uint SetThreadExecutionState(uint flags);
}
