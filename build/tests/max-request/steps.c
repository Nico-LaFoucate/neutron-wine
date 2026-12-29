/* mr.exe -- maximize requests in quick succession, and the plain state changes around them. After every step the window
 * must be what the LAST call asked for (Windows). "READY n name want" lines: the harness asks KWin, then creates C:\t\go */
#include <windows.h>
#include <stdio.h>
static HWND h, dlg; static int bad;
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_PAINT) { PAINTSTRUCT ps; HDC dc = BeginPaint(w, &ps); RECT c; GetClientRect(w, &c); FillRect(dc, &c, (HBRUSH)GetStockObject(GRAY_BRUSH)); EndPaint(w, &ps); return 0; }
    return DefWindowProcW(w, m, wp, lp);
}
static void pump(int n) { DWORD e = GetTickCount() + n; MSG m; while ((int)(e - GetTickCount()) > 0) { while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&m); MsgWaitForMultipleObjects(0, NULL, FALSE, 20, QS_ALLINPUT); } }
static void check(HWND w, const char *name, int want, const RECT *r)   /* want: 0 normal 3 maximized 6 minimized */
{
    RECT g; int is, i; pump(700); GetWindowRect(w, &g); is = IsIconic(w) ? 6 : IsZoomed(w) ? 3 : 0;
    if (is != want || (r && want == 0 && !EqualRect(r, &g))) { bad++; printf("FAIL win32 "); }
    printf("READY %s %s want %d is %d rect (%ld,%ld)-(%ld,%ld)\n", w == h ? "main" : "dlg", name, want, is, g.left, g.top, g.right, g.bottom); fflush(stdout);
    for (i = 0; i < 60 && !DeleteFileW(L"C:\\t\\go"); i++) pump(50);
}
static void place(HWND w, int cmd, const RECT *r) { WINDOWPLACEMENT p = { sizeof(p) }; GetWindowPlacement(w, &p); p.showCmd = cmd; if (r) p.rcNormalPosition = *r; p.flags = 0; SetWindowPlacement(w, &p); }
int main(void)
{
    WNDCLASSW wc = { 0, proc }; RECT a = { 300, 300, 1500, 1200 }, b = { 500, 400, 1900, 1500 }, d = { 700, 500, 1500, 1100 }, m; int i; LONG st; MONITORINFO mi = { sizeof(mi) };
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); DeleteFileW(L"C:\\t\\go");
    wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"mrw"; wc.hCursor = LoadCursorW(0, (LPCWSTR)IDC_ARROW); RegisterClassW(&wc);
    h = CreateWindowExW(0, L"mrw", L"mr", WS_OVERLAPPEDWINDOW, a.left, a.top, a.right - a.left, a.bottom - a.top, 0, 0, wc.hInstance, 0);
    ShowWindow(h, SW_SHOWNORMAL);                                   check(h, "shown", 0, &a);
    ShowWindow(h, SW_MAXIMIZE);                                     check(h, "max", 3, 0);
    ShowWindow(h, SW_RESTORE);                                      check(h, "restore", 0, &a);
    ShowWindow(h, SW_MAXIMIZE); ShowWindow(h, SW_RESTORE);          check(h, "max+restore", 0, &a);
    ShowWindow(h, SW_MAXIMIZE); pump(20); ShowWindow(h, SW_RESTORE); check(h, "max+20ms+restore", 0, &a);
    ShowWindow(h, SW_MAXIMIZE); ShowWindow(h, SW_RESTORE); ShowWindow(h, SW_MAXIMIZE); check(h, "max+restore+max", 3, 0);
    ShowWindow(h, SW_RESTORE); ShowWindow(h, SW_MAXIMIZE);          check(h, "restore+max", 3, 0);
    place(h, SW_SHOWNORMAL, &b); place(h, SW_SHOWMAXIMIZED, 0);     check(h, "place1+place3", 3, 0);
    ShowWindow(h, SW_RESTORE); pump(15); ShowWindow(h, SW_MAXIMIZE); check(h, "restore+15ms+max", 3, 0);
    ShowWindow(h, SW_RESTORE); Sleep(60); ShowWindow(h, SW_MAXIMIZE); check(h, "restore+busy60+max", 3, 0);
    ShowWindow(h, SW_RESTORE); pump(400); ShowWindow(h, SW_MAXIMIZE); Sleep(60); ShowWindow(h, SW_RESTORE); check(h, "max+busy60+restore", 0, 0);
    ShowWindow(h, SW_MAXIMIZE); Sleep(60); ShowWindow(h, SW_RESTORE); Sleep(60); ShowWindow(h, SW_MAXIMIZE); check(h, "max+busy+restore+busy+max", 3, 0);
    for (i = 0; i < 6; i++) { ShowWindow(h, i & 1 ? SW_MAXIMIZE : SW_RESTORE); pump(i * 3); } check(h, "flips-end-max", 3, 0);
    for (i = 0; i < 7; i++) { ShowWindow(h, i & 1 ? SW_MAXIMIZE : SW_RESTORE); pump(i * 3); } check(h, "flips-end-normal", 0, 0);
    ShowWindow(h, SW_MAXIMIZE);                                     check(h, "max2", 3, 0);
    ShowWindow(h, SW_MINIMIZE);                                     check(h, "min", 6, 0);
    ShowWindow(h, SW_RESTORE);                                      check(h, "min-restore", 3, 0);
    dlg = CreateWindowExW(0, L"mrw", L"mrdlg", WS_OVERLAPPEDWINDOW, d.left, d.top, d.right - d.left, d.bottom - d.top, h, 0, wc.hInstance, 0);
    ShowWindow(dlg, SW_SHOWNORMAL);                                 check(dlg, "dialog", 0, 0);
    ShowWindow(dlg, SW_MAXIMIZE); ShowWindow(dlg, SW_RESTORE); ShowWindow(dlg, SW_MAXIMIZE); check(dlg, "dialog-flip-max", 3, 0);
    ShowWindow(dlg, SW_RESTORE);                                    check(dlg, "dialog-restore", 0, 0);
    DestroyWindow(dlg);                                             check(h, "dialog-closed", 3, 0);
    GetMonitorInfoW(MonitorFromWindow(h, 2), &mi); m = mi.rcMonitor; st = GetWindowLongW(h, GWL_STYLE);   /* full screen and back */
    ShowWindow(h, SW_RESTORE); SetWindowLongW(h, GWL_STYLE, WS_POPUP | WS_VISIBLE); SetWindowPos(h, 0, m.left, m.top, m.right - m.left, m.bottom - m.top, SWP_FRAMECHANGED | SWP_NOZORDER); check(h, "fullscreen", 0, 0);
    SetWindowLongW(h, GWL_STYLE, st & ~WS_MAXIMIZE); SetWindowPos(h, 0, a.left, a.top, a.right - a.left, a.bottom - a.top, SWP_FRAMECHANGED | SWP_NOZORDER); ShowWindow(h, SW_MAXIMIZE); check(h, "fullscreen-to-max", 3, 0);
    ShowWindow(h, SW_RESTORE); SetWindowPos(h, 0, b.left, b.top, b.right - b.left, b.bottom - b.top, SWP_NOZORDER); check(h, "restore+move", 0, &b);
#define FS(on, max) do { if (on) { ShowWindow(h, SW_RESTORE); SetWindowLongW(h, GWL_STYLE, WS_POPUP | WS_VISIBLE); SetWindowPos(h, 0, m.left, m.top, m.right - m.left, m.bottom - m.top, SWP_FRAMECHANGED | SWP_NOZORDER); } \
    else { SetWindowLongW(h, GWL_STYLE, st & ~WS_MAXIMIZE); SetWindowPos(h, 0, a.left, a.top, a.right - a.left, a.bottom - a.top, SWP_FRAMECHANGED | SWP_NOZORDER); if (max) ShowWindow(h, SW_MAXIMIZE); } } while (0)
    FS(1, 0); FS(0, 0);                 check(h, "full+leave", 0, 0);
    FS(1, 0); FS(0, 1);                 check(h, "full+max", 3, 0);
    FS(1, 0); Sleep(40); FS(0, 0); Sleep(40); FS(1, 0); check(h, "full+busy+leave+busy+full", 0, 0);
    FS(0, 0); pump(10); FS(1, 0);       check(h, "leave+full", 0, 0);
    FS(0, 0);                           check(h, "leave", 0, 0);
    ShowWindow(h, SW_HIDE); pump(300); ShowWindow(h, SW_SHOWMAXIMIZED); check(h, "hide+showmax", 3, 0);
    ShowWindow(h, SW_HIDE); ShowWindow(h, SW_SHOW); place(h, SW_SHOWNORMAL, &a); place(h, SW_SHOWMAXIMIZED, 0); check(h, "remap+place1+place3", 3, 0);
    printf("SAVED END bad %d\n", bad); return 0;
}
