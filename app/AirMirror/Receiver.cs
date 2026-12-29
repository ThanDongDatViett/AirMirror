using System.Diagnostics;
using System.IO;
using System.Text;

namespace AirMirror;

/// <summary>Runs the AirPlay receiver (a modified UxPlay) as a child process.</summary>
public sealed class Receiver
{
    private readonly SemaphoreSlim _gate = new(1, 1);
    private readonly Queue<string> _lastLines = new();
    private Process? _process;

    /// <summary>Event name and its arguments. Raised on a background thread.</summary>
    public event Action<string, string>? Event;

    /// <summary>The receiver stopped by itself; the argument is the end of its log.</summary>
    public event Action<string>? Crashed;

    public async Task StartAsync(IntPtr window, Settings settings)
    {
        await _gate.WaitAsync();
        try
        {
            await StopCoreAsync();
            var (exe, libraries, packaged) = FindCore();
            StopStrayReceivers(exe);

            var info = new ProcessStartInfo(exe)
            {
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardInput = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                StandardInputEncoding = new UTF8Encoding(false),
                StandardOutputEncoding = Encoding.UTF8,
                StandardErrorEncoding = Encoding.UTF8,
                WorkingDirectory = Settings.Folder,
            };
            info.ArgumentList.Add("-rc");
            info.ArgumentList.Add(WriteOptions(window, settings));
            info.Environment["PATH"] = libraries + ";" + Environment.GetEnvironmentVariable("PATH");

            if (packaged)
            {
                // use only the plugins that come with the app, whatever else is installed on this PC
                string plugins = Path.Combine(Path.GetDirectoryName(libraries)!, "lib", "gstreamer-1.0");
                info.Environment["GST_PLUGIN_SYSTEM_PATH_1_0"] = plugins;
                info.Environment["GST_PLUGIN_PATH_1_0"] = "";
                info.Environment["GST_REGISTRY_1_0"] = Path.Combine(Settings.Folder, "gst-registry.bin");
                info.Environment["GST_REGISTRY_FORK"] = "no";
            }

            lock (_lastLines) _lastLines.Clear();
            var process = new Process { StartInfo = info, EnableRaisingEvents = true };
            process.OutputDataReceived += (_, e) => OnLine(process, e.Data);
            process.ErrorDataReceived += (_, e) => OnLine(process, e.Data);
            process.Exited += (_, _) =>
            {
                if (Interlocked.CompareExchange(ref _process, null, process) != process) return;
                process.WaitForExit();
                string log;
                lock (_lastLines) log = string.Join("\n", _lastLines);
                Crashed?.Invoke(log);
            };
            _process = process;
            try { process.Start(); }
            catch { _process = null; throw; }
            process.BeginOutputReadLine();
            process.BeginErrorReadLine();
        }
        finally { _gate.Release(); }
    }

    public async Task StopAsync()
    {
        await _gate.WaitAsync();
        try { await StopCoreAsync(); }
        finally { _gate.Release(); }
    }

    public void TakeSnapshot(string path) => Send("snapshot " + path.Replace('\\', '/'));
    public void StartRecording(string pathWithoutExtension) => Send("record " + pathWithoutExtension.Replace('\\', '/'));
    public void StopRecording() => Send("stop-record");

    private void Send(string command)
    {
        try { _process?.StandardInput.WriteLine(command); _process?.StandardInput.Flush(); }
        catch (Exception e) when (e is IOException or InvalidOperationException) { } // it just stopped; Crashed reports it
    }

    private async Task StopCoreAsync()
    {
        var process = Interlocked.Exchange(ref _process, null);
        if (process is null) return;
        try
        {
            // a normal stop completes a running recording and tells the iPhone that this receiver is gone
            await process.StandardInput.WriteLineAsync("quit").ConfigureAwait(false);
            process.StandardInput.Close();
            await process.WaitForExitAsync().WaitAsync(TimeSpan.FromSeconds(25)).ConfigureAwait(false);
        }
        catch (Exception e) when (e is IOException or TimeoutException or InvalidOperationException)
        {
            try { process.Kill(); await process.WaitForExitAsync().ConfigureAwait(false); }
            catch (InvalidOperationException) { }
        }
    }

    private void OnLine(Process source, string? line)
    {
        if (string.IsNullOrWhiteSpace(line) || source != _process) return;
        if (line.StartsWith("@AM "))
        {
            var parts = line[4..].Split('|', 2);
            Event?.Invoke(parts[0].Trim(), parts.Length > 1 ? parts[1].Trim() : "");
            return;
        }
        lock (_lastLines)
        {
            _lastLines.Enqueue(line);
            while (_lastLines.Count > 12) _lastLines.Dequeue();
        }
    }

    private static string WriteOptions(IntPtr window, Settings settings)
    {
        Directory.CreateDirectory(Settings.Folder);
        string folder = Settings.Folder.Replace('\\', '/');
        var options = new List<string>
        {
            $"n \"{Settings.CleanName(settings.Name)}\"",
            "nh",
            "p 7100",
            "vs d3d12videosink",
            "as wasapisink",
            $"s {settings.Resolution * 16 / 9}x{settings.Resolution}@60",
            $"fps {settings.Fps}",
            $"lowlat {(settings.Smooth ? 20 : -80)}",
            "nofreeze",
            $"apphost {window.ToInt64()}",
        };
        if (settings.RequirePin)
        {
            options.Add("pin");
            options.Add($"reg \"{folder}/paired-devices.txt\"");
            options.Add($"key \"{folder}/receiver-key.pem\"");
        }
        // an option file, not arguments: it keeps names with Vietnamese letters intact
        string path = Path.Combine(Settings.Folder, "receiver-options.txt");
        File.WriteAllText(path, string.Join("\n", options) + "\n", new UTF8Encoding(false));
        return path;
    }

    private static (string Exe, string Libraries, bool Packaged) FindCore()
    {
        string? custom = Environment.GetEnvironmentVariable("AIRMIRROR_CORE");
        string packaged = Path.Combine(AppContext.BaseDirectory, "core", "bin", "uxplay.exe");
        if (string.IsNullOrEmpty(custom) && File.Exists(packaged)) return (packaged, Path.GetDirectoryName(packaged)!, true);
        for (var dir = new DirectoryInfo(AppContext.BaseDirectory); dir != null; dir = dir.Parent)
        {
            string built = Path.Combine(dir.FullName, "uxplay-src", "build", "uxplay.exe");
            if (!File.Exists(built)) continue;
            string libraries = Path.Combine(dir.FullName, "msys64", "ucrt64", "bin");
            return (string.IsNullOrEmpty(custom) ? built : custom, libraries, false);
        }
        throw new FileNotFoundException("Không tìm thấy bộ nhận uxplay.exe.");
    }

    /// <summary>Only one receiver can use the network ports; the .cmd launchers may have left one running.</summary>
    private static void StopStrayReceivers(string exe)
    {
        foreach (var p in Process.GetProcessesByName("uxplay"))
        {
            try
            {
                if (!string.Equals(p.MainModule?.FileName, exe, StringComparison.OrdinalIgnoreCase)) continue;
                p.Kill();
                p.WaitForExit(3000);
            }
            catch (Exception e) when (e is InvalidOperationException or System.ComponentModel.Win32Exception) { }
        }
    }
}
