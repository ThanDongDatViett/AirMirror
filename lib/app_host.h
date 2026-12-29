/*
 * AirMirror addition to UxPlay (GPLv3 or later): lets a Windows GUI host this process.
 *
 *  -apphost <hwnd>   draw the video in a child of that window, print events for the GUI on
 *                    stdout ("@AM <event>|<args>"), and stop when "quit" or end-of-file
 *                    arrives on stdin (so the receiver never outlives the GUI).
 *
 * The child window belongs to this process because GStreamer subclasses the window it is given,
 * which is impossible for a window of another process.  It is disabled so that mouse and keyboard
 * go to the GUI.  The GUI resizes it.
 */
#ifndef APP_HOST_H
#define APP_HOST_H

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#endif

namespace app_host {

static bool enabled = false;

static void event(const char *format, ...) {
    if (!enabled) return;
    char text[2048];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    printf("\n@AM %s\n", text);
    fflush(stdout);
}

#ifdef _WIN32
static HWND parent_window = NULL;
static HWND child_window = NULL;

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (msg == WM_CLOSE) return 0;
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

static DWORD WINAPI window_thread(LPVOID ready) {
    WNDCLASSW wc = {};
    wc.lpfnWndProc = window_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hbrBackground = (HBRUSH) GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"AirMirrorVideo";
    RegisterClassW(&wc);
    RECT rc = {};
    GetClientRect(parent_window, &rc);
    child_window = CreateWindowExW(WS_EX_NOPARENTNOTIFY, wc.lpszClassName, L"",
                                   WS_CHILD | WS_VISIBLE | WS_DISABLED | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                                   0, 0, rc.right, rc.bottom, parent_window, NULL, wc.hInstance, NULL);
    SetEvent((HANDLE) ready);
    MSG msg;
    while (child_window && GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

/* returns the window for the video renderer, or 0 on failure */
static uintptr_t create_window(uintptr_t parent) {
    /* must match the GUI process, or Windows refuses or rescales the child window */
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    parent_window = (HWND) parent;
    if (!IsWindow(parent_window)) return 0;
    HANDLE ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    HANDLE thread = CreateThread(NULL, 0, window_thread, ready, 0, NULL);
    if (!thread) return 0;
    WaitForSingleObject(ready, 5000);
    CloseHandle(thread);
    return (uintptr_t) child_window;
}

static void (*quit_handler)();
static void (*command_handler)(const char *name, const char *arg);

/* reads "<command> <argument>" lines */
static DWORD WINAPI stdin_thread(LPVOID) {
    static char line[4096];
    while (fgets(line, sizeof(line), stdin)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strcmp(line, "quit")) break;
        char *arg = strchr(line, ' ');
        if (arg) *arg++ = 0;
        command_handler(line, arg ? arg : "");
    }
    quit_handler();
    Sleep(25000);       /* normally over in less than a second; completing a recording can take longer */
    ExitProcess(0);
    return 0;
}

static void watch_stdin(void (*on_quit)(), void (*on_command)(const char *, const char *)) {
    quit_handler = on_quit;
    command_handler = on_command;
    HANDLE thread = CreateThread(NULL, 0, stdin_thread, NULL, 0, NULL);
    if (thread) CloseHandle(thread);
}
#endif

}
#endif
