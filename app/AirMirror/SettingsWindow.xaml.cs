using System.Windows;

namespace AirMirror;

public partial class SettingsWindow : Window
{
    private readonly Settings _settings;

    /// <summary>The receiver has to start again to use the new values.</summary>
    public bool NeedsRestart { get; private set; }

    public SettingsWindow(Settings settings)
    {
        InitializeComponent();
        _settings = settings;
        NameBox.Text = settings.Name;
        PinBox.IsChecked = settings.RequirePin;
        FolderText.Text = settings.SaveFolder;
        (settings.Resolution switch { 720 => Res720, 1440 => Res1440, _ => Res1080 }).IsChecked = true;
        (settings.Fps == 30 ? Fps30 : Fps60).IsChecked = true;
        Loaded += (_, _) => { NameBox.Focus(); NameBox.SelectAll(); };
    }

    private void Browse_Click(object sender, RoutedEventArgs e)
    {
        var dialog = new Microsoft.Win32.OpenFolderDialog { Title = "Chọn thư mục lưu ảnh và video" };
        if (System.IO.Directory.Exists(FolderText.Text)) dialog.InitialDirectory = FolderText.Text;
        if (dialog.ShowDialog(this) == true) FolderText.Text = dialog.FolderName;
    }

    private void Save_Click(object sender, RoutedEventArgs e)
    {
        string name = Settings.CleanName(NameBox.Text);
        bool pin = PinBox.IsChecked == true;
        int resolution = Res720.IsChecked == true ? 720 : Res1440.IsChecked == true ? 1440 : 1080;
        int fps = Fps30.IsChecked == true ? 30 : 60;
        NeedsRestart = name != _settings.Name || pin != _settings.RequirePin
            || resolution != _settings.Resolution || fps != _settings.Fps;
        bool changed = NeedsRestart || FolderText.Text != _settings.SaveFolder;
        _settings.Name = name;
        _settings.RequirePin = pin;
        _settings.Resolution = resolution;
        _settings.Fps = fps;
        _settings.SaveFolder = FolderText.Text;
        DialogResult = changed;
    }
}
