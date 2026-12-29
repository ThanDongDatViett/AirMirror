using System.Windows;

namespace AirMirror;

public partial class App : Application
{
    private Mutex? _single;

    protected override void OnStartup(StartupEventArgs e)
    {
        _single = new Mutex(true, @"Local\AirMirror.App", out bool first);
        if (!first)
        {
            MessageBox.Show("AirMirror đang chạy rồi.", "AirMirror", MessageBoxButton.OK, MessageBoxImage.Information);
            Shutdown();
            return;
        }
        base.OnStartup(e);
        new MainWindow().Show();
    }
}
