/* pl.exe MODE L T R B SHOWCMD -- does what Premiere does at a start with a saved window place:
 * hidden CW_USEDEFAULT frame 1280x1024, ShowWindow(SW_MAXIMIZE), ~36 ms busy (no message loop), then the saved
 * WINDOWPLACEMENT (max -1,-1 min -1,-1 normal L,T,R,B in workspace coordinates, showCmd). MODE: start = keep it;
 * cycle = later SC_MAXIMIZE (the user), then print what would be saved; noset = no SetWindowPlacement;
 * prem = as start, but ShowCmd 3 as Premiere sets it: SW_SHOWNORMAL, then SW_SHOWMAXIMIZED at once;
 * wait = the outside (compositor) changes it, print every second; cyclerest = SC_MAXIMIZE then SC_RESTORE */
#include <windows.h>
#include <stdio.h>
static HWND h; static LARGE_INTEGER t0, f;
static double ms(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return (t.QuadPart - t0.QuadPart) * 1000.0 / f.QuadPart; }
static void show(const char *w)
{
    RECT r; WINDOWPLACEMENT p = { sizeof(p) }; MONITORINFO mi = { sizeof(mi) };
    GetWindowRect(h, &r); GetWindowPlacement(h, &p); GetMonitorInfoW(MonitorFromWindow(h, 2), &mi);
    printf("%7.1f %-12s style %08lx zoomed %d rect (%ld,%ld)-(%ld,%ld) placement show %u normal (%ld,%ld)-(%ld,%ld) work (%ld,%ld)-(%ld,%ld) dpi %u\n",
           ms(), w, (unsigned long)GetWindowLongW(h, GWL_STYLE), IsZoomed(h), r.left, r.top, r.right, r.bottom, p.showCmd,
           p.rcNormalPosition.left, p.rcNormalPosition.top, p.rcNormalPosition.right, p.rcNormalPosition.bottom,
           mi.rcWork.left, mi.rcWork.top, mi.rcWork.right, mi.rcWork.bottom, GetDpiForWindow(h));
    fflush(stdout);
}
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_WINDOWPOSCHANGED) { WINDOWPOS *p = (WINDOWPOS *)lp; printf("%7.1f   POSCHANGED %d,%d %dx%d flags %x zoomed %d\n", ms(), p->x, p->y, p->cx, p->cy, p->flags, IsZoomed(w)); fflush(stdout); }
    if (m == WM_SIZE) { printf("%7.1f   SIZE type %u %ux%u\n", ms(), (unsigned)wp, LOWORD(lp), HIWORD(lp)); fflush(stdout); }
    if (m == WM_PAINT) { PAINTSTRUCT ps; HDC dc = BeginPaint(w, &ps); RECT c; GetClientRect(w, &c); FillRect(dc, &c, (HBRUSH)GetStockObject(GRAY_BRUSH)); FrameRect(dc, &c, (HBRUSH)GetStockObject(WHITE_BRUSH)); EndPaint(w, &ps); return 0; }
    if (m == WM_DESTROY) PostQuitMessage(0);
    return DefWindowProcW(w, m, wp, lp);
}
static void pump(int n) { DWORD e = GetTickCount() + n; MSG m; while ((int)(e - GetTickCount()) > 0) { while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&m); MsgWaitForMultipleObjects(0, NULL, FALSE, 20, QS_ALLINPUT); } }
int main(int c, char **v)
{
    WNDCLASSW wc = { CS_HREDRAW | CS_VREDRAW, proc }; WINDOWPLACEMENT p = { sizeof(p) }; const char *mode = c > 1 ? v[1] : "start"; int i;
    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"Premiere Pro Like"; wc.hCursor = LoadCursorW(0, (LPCWSTR)IDC_ARROW); RegisterClassW(&wc);
    h = CreateWindowExW(WS_EX_WINDOWEDGE, wc.lpszClassName, L"pl", WS_OVERLAPPEDWINDOW | WS_CLIPSIBLINGS, CW_USEDEFAULT, CW_USEDEFAULT, 1280, 1024, 0, 0, wc.hInstance, 0);
    show("created");
    ShowWindow(h, SW_MAXIMIZE); UpdateWindow(h); show("maximized");
    if (strcmp(mode, "noset"))
    {
        Sleep(36);
        p.ptMaxPosition.x = p.ptMaxPosition.y = p.ptMinPosition.x = p.ptMinPosition.y = -1;
        SetRect(&p.rcNormalPosition, atoi(v[2]), atoi(v[3]), atoi(v[4]), atoi(v[5])); p.showCmd = atoi(v[6]);
        if (!strcmp(mode, "prem") && p.showCmd == 3) { p.showCmd = 1; SetWindowPlacement(h, &p); p.showCmd = 3; } /* Premiere's ApplyWindowStateData */
        i = SetWindowPlacement(h, &p); printf("SetWindowPlacement show %u ret %d\n", p.showCmd, i); show("placed");
    }
    pump(3000); show("shown");
    if (!strncmp(mode, "cycle", 5)) { SendMessageW(h, WM_SYSCOMMAND, SC_MAXIMIZE, 0); pump(2000); show("SC_MAXIMIZE"); }
    if (!strcmp(mode, "cyclerest")) { SendMessageW(h, WM_SYSCOMMAND, SC_RESTORE, 0); pump(2000); show("SC_RESTORE"); }
    if (!strcmp(mode, "wait")) for (i = 0; i < 9; i++) { pump(1000); show("wait"); }
    pump(2500); show("SAVED");
    return 0;
}
