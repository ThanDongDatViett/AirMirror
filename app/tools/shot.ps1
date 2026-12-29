# Saves a picture of the AirMirror window only (test helper).
param([string]$Out, [string]$Title = 'AirMirror')
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class W {
  [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr v);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("dwmapi.dll")] public static extern int DwmGetWindowAttribute(IntPtr h, int a, out R r, int s);
  public struct R { public int L, T, Rt, B; }
}
'@
[W]::SetProcessDpiAwarenessContext([IntPtr](-4)) | Out-Null
$p = Get-Process AirMirror -ErrorAction Stop | Select-Object -First 1
$h = $p.MainWindowHandle
[W]::SetForegroundWindow($h) | Out-Null
Start-Sleep -Milliseconds 700
$r = New-Object W+R
[W]::DwmGetWindowAttribute($h, 9, [ref]$r, 16) | Out-Null
$b = New-Object Drawing.Bitmap ($r.Rt - $r.L), ($r.B - $r.T)
$g = [Drawing.Graphics]::FromImage($b)
$g.CopyFromScreen($r.L, $r.T, 0, 0, $b.Size)
$b.Save($Out); $g.Dispose(); $b.Dispose()
"saved $($r.Rt - $r.L)x$($r.B - $r.T)"
