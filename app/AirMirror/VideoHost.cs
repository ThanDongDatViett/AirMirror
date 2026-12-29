using System.Runtime.InteropServices;
using System.Windows.Interop;

namespace AirMirror;

/// <summary>A native window inside the app that the receiver process draws the video into.</summary>
public sealed class VideoHost : HwndHost
{
    private const string ClassName = "AirMirrorHost";
    private static readonly WndProcDelegate DefaultProc = DefWindowProc;
    private static bool _registered;

    public event Action? DoubleClicked;

    protected override HandleRef BuildWindowCore(HandleRef parent)
    {
        IntPtr instance = GetModuleHandle(null);
        if (!_registered)
        {
            var wc = new WNDCLASS
            {
                style = 0x0008, // CS_DBLCLKS
                lpfnWndProc = DefaultProc,
                hInstance = instance,
                hCursor = LoadCursor(IntPtr.Zero, 32512),
                hbrBackground = GetStockObject(4), // black
                lpszClassName = ClassName,
            };
            _registered = RegisterClass(ref wc) != 0;
        }
        const int childClipped = 0x40000000 | 0x02000000 | 0x04000000; // WS_CHILD | CLIPCHILDREN | CLIPSIBLINGS
        IntPtr hwnd = CreateWindowEx(0, ClassName, "", childClipped, 0, 0, 10, 10, parent.Handle, IntPtr.Zero, instance, IntPtr.Zero);
        if (hwnd == IntPtr.Zero) throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
        return new HandleRef(this, hwnd);
    }

    protected override void DestroyWindowCore(HandleRef hwnd) => DestroyWindow(hwnd.Handle);

    protected override IntPtr WndProc(IntPtr hwnd, int msg, IntPtr wParam, IntPtr lParam, ref bool handled)
    {
        const int WM_SIZE = 0x0005, WM_LBUTTONDBLCLK = 0x0203;
        if (msg == WM_SIZE) FitChild();
        if (msg == WM_LBUTTONDBLCLK) DoubleClicked?.Invoke();
        return base.WndProc(hwnd, msg, wParam, lParam, ref handled);
    }

    /// <summary>Makes the receiver's window fill this one.</summary>
    public void FitChild()
    {
        if (Handle == IntPtr.Zero) return;
        IntPtr child = GetWindow(Handle, 5); // GW_CHILD
        if (child == IntPtr.Zero || !GetClientRect(Handle, out RECT r)) return;
        // asynchronous, so that a busy receiver cannot freeze the app
        SetWindowPos(child, IntPtr.Zero, 0, 0, r.Right, r.Bottom, 0x4000 | 0x0010 | 0x0004);
    }

    private delegate IntPtr WndProcDelegate(IntPtr hwnd, uint msg, IntPtr wParam, IntPtr lParam);

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct WNDCLASS
    {
        public uint style;
        public WndProcDelegate lpfnWndProc;
        public int cbClsExtra, cbWndExtra;
        public IntPtr hInstance, hIcon, hCursor, hbrBackground;
        public string? lpszMenuName;
        public string lpszClassName;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct RECT { public int Left, Top, Right, Bottom; }

    [DllImport("user32.dll", CharSet = CharSet.Unicode, EntryPoint = "DefWindowProcW")]
    private static extern IntPtr DefWindowProc(IntPtr hwnd, uint msg, IntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll", CharSet = CharSet.Unicode, EntryPoint = "RegisterClassW", SetLastError = true)]
    private static extern ushort RegisterClass(ref WNDCLASS wc);
    [DllImport("user32.dll", CharSet = CharSet.Unicode, EntryPoint = "CreateWindowExW", SetLastError = true)]
    private static extern IntPtr CreateWindowEx(int exStyle, string cls, string name, int style, int x, int y, int w, int h,
        IntPtr parent, IntPtr menu, IntPtr instance, IntPtr param);
    [DllImport("user32.dll")] private static extern bool DestroyWindow(IntPtr hwnd);
    [DllImport("user32.dll")] private static extern IntPtr GetWindow(IntPtr hwnd, uint cmd);
    [DllImport("user32.dll")] private static extern bool GetClientRect(IntPtr hwnd, out RECT rect);
    [DllImport("user32.dll")] private static extern bool SetWindowPos(IntPtr hwnd, IntPtr after, int x, int y, int w, int h, uint flags);
    [DllImport("user32.dll", EntryPoint = "LoadCursorW")] private static extern IntPtr LoadCursor(IntPtr instance, int name);
    [DllImport("gdi32.dll")] private static extern IntPtr GetStockObject(int index);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] private static extern IntPtr GetModuleHandle(string? name);
}
