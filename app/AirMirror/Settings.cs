using System.IO;
using System.Text.Json;

namespace AirMirror;

public sealed class Settings
{
    public string Name { get; set; } = "AirMirror";
    public bool RequirePin { get; set; }
    public bool Smooth { get; set; }

    /// <summary>Requested picture height: 720, 1080 or 1440. The iPhone may send less.</summary>
    public int Resolution { get; set; } = 1080;

    /// <summary>Requested limit of frames per second: 30 or 60.</summary>
    public int Fps { get; set; } = 60;

    public string SaveFolder { get; set; } = DefaultSaveFolder;

    public static string DefaultSaveFolder =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyVideos), "AirMirror");

    public static string Folder { get; } =
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "AirMirror");

    private static string FilePath => Path.Combine(Folder, "settings.json");

    public static Settings Load()
    {
        try
        {
            var s = JsonSerializer.Deserialize<Settings>(File.ReadAllText(FilePath)) ?? new Settings();
            s.Name = CleanName(s.Name);
            if (s.Resolution is not (720 or 1080 or 1440)) s.Resolution = 1080;
            if (s.Fps is not (30 or 60)) s.Fps = 60;
            if (!Path.IsPathFullyQualified(s.SaveFolder ?? "")) s.SaveFolder = DefaultSaveFolder;
            return s;
        }
        catch (Exception e) when (e is IOException or JsonException or UnauthorizedAccessException)
        {
            return new Settings();
        }
    }

    public void Save()
    {
        Directory.CreateDirectory(Folder);
        File.WriteAllText(FilePath, JsonSerializer.Serialize(this));
    }

    /// <summary>A path in the save folder, without extension, that no file uses yet.</summary>
    public string NewFileBase()
    {
        Directory.CreateDirectory(SaveFolder);
        string path = Path.Combine(SaveFolder, $"AirMirror {DateTime.Now:yyyy-MM-dd HH-mm-ss}");
        string result = path;
        for (int i = 1; File.Exists(result + ".png") || File.Exists(result + ".mp4"); i++) result = $"{path}-{i}";
        return result;
    }

    /// <summary>Removes characters that would break the receiver's option file.</summary>
    public static string CleanName(string? name)
    {
        var clean = new string((name ?? "").Where(c => !char.IsControl(c) && c is not ('"' or '\'' or '\\' or '@')).ToArray()).Trim();
        if (clean.Length > 40) clean = clean[..40].Trim();
        return clean.Length == 0 ? "AirMirror" : clean;
    }
}
