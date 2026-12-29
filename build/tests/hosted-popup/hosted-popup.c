/* hosted-popup.c -- the popups of a page engine that lives in another process's window (a CEP panel), without the engine.
 * hosted-popup.exe a : the program; starts "b HWND", which puts its child window (20,20 500x260, dark blue on X11, invisible on Wayland) into the program's window.
 * Click the child, then type:  1 list without an owner, WS_POPUP | WS_THICKFRAME, NOACTIVATE | TOOLWINDOW (green)   2 tooltip without an owner, NOACTIVATE | TRANSPARENT | TOPMOST (yellow)
 *   3 menu owned by a hidden window of process b   0 close   5 / 6 the program's OWN panel with the list's styles, unowned / owned (red): must stay an ordinary window
 * Log C:\hosted-popup\hp.log. Right: the child gets no killfocus for 1, 2, 3; every key arrives in it; Escape ends the menu. */
#include <windows.h>
#include <stdio.h>
static char role; static HWND w, child, pop, hid; static COLORREF col;
static void lg(const char *f, ...) { va_list a; FILE *o = fopen("C:\\hosted-popup\\hp.log", "a"); if (!o) return; fprintf(o, "%c ", role); va_start(a, f); vfprintf(o, f, a); va_end(a); fputc('\n', o); fclose(o); }
static LRESULT CALLBACK pp(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_ERASEBKGND) { RECT r; HBRUSH b = CreateSolidBrush(col); GetClientRect(h, &r); FillRect((HDC)wp, &r, b); DeleteObject(b); return 1; }
    if (m == WM_NCCALCSIZE) return 0;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_LBUTTONDOWN) lg("popup click %d,%d", (short)LOWORD(lp), (short)HIWORD(lp));
    if (m == WM_ACTIVATE) lg("popup activate %d", LOWORD(wp));
    return DefWindowProcA(h, m, wp, lp);
}
static void show(DWORD style, DWORD ex, HWND ref, HWND owner, COLORREF c, int dy)
{
    POINT p = {40, dy}; ClientToScreen(ref, &p); if (pop) DestroyWindow(pop); col = c;
    pop = CreateWindowExA(ex, "hpp", "", style, p.x, p.y, 220, 116, owner, 0, 0, 0); ShowWindow(pop, SW_SHOWNOACTIVATE); UpdateWindow(pop); lg("popup %p at %ld,%ld", pop, p.x, p.y);
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m)
    {
    case WM_ACTIVATE: if (h != hid) lg("activate %d", LOWORD(wp)); break;
    case WM_SETFOCUS: lg("setfocus"); break;
    case WM_KILLFOCUS: lg("killfocus"); break;
    case WM_LBUTTONDOWN: lg("click"); SetFocus(h); break;
    case WM_APP: if (wp) show(WS_POPUP | WS_THICKFRAME | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, h, wp == 6 ? h : 0, RGB(255,0,0), 300); else if (pop) { DestroyWindow(pop); pop = 0; } return 0;
    case WM_CHAR: lg("char %c", (int)wp);
        if (wp == '1') show(WS_POPUP | WS_THICKFRAME | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, h, 0, RGB(0,200,0), 60);
        if (wp == '2') show(WS_POPUP | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_TOPMOST, h, 0, RGB(255,255,0), 60);
        if (wp == '3') { HMENU mn = CreatePopupMenu(); POINT p = {40, 60}; int i; for (i = 0; i < 4; i++) AppendMenuA(mn, 0, 100 + i, "a menu line"); ClientToScreen(h, &p); if (!hid) hid = CreateWindowExA(0, "hpb", "", WS_POPUP, 0, 0, 0, 0, 0, 0, 0, 0); i = TrackPopupMenu(mn, TPM_RETURNCMD, p.x, p.y, 0, hid, 0); lg("menu %d", i); DestroyMenu(mn); }
        if (wp == '0' && pop) { DestroyWindow(pop); pop = 0; }
        if (wp == '5' || wp == '6' || wp == '9') PostMessageA(GetAncestor(h, GA_ROOT), WM_APP, wp == '9' ? 0 : wp - '0', 0);
        if (wp == 'q') PostMessageA(GetAncestor(h, GA_ROOT), WM_CLOSE, 0, 0);
        return 0;
    case WM_ERASEBKGND: { RECT r; HBRUSH b = CreateSolidBrush(role == 'b' ? RGB(34,51,68) : RGB(0,192,255)); GetClientRect(h, &r); FillRect((HDC)wp, &r, b); DeleteObject(b); return 1; }
    case WM_DESTROY: if (h != hid) PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(h, m, wp, lp);
}
int main(int c, char **v)
{
    WNDCLASSA wc = {0}; MSG m; role = v[1][0]; SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    wc.hCursor = LoadCursorA(0, (char *)IDC_ARROW); wc.lpfnWndProc = pp; wc.lpszClassName = "hpp"; RegisterClassA(&wc); wc.lpfnWndProc = proc; wc.lpszClassName = role == 'a' ? "hpa" : "hpb"; RegisterClassA(&wc);
    if (role == 'a')
    {
        char s[300], self[260]; STARTUPINFOA si = {sizeof(si)}; PROCESS_INFORMATION pi; GetModuleFileNameA(0, self, 260);
        w = CreateWindowExA(0, "hpa", "hosted-popup", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN, 200, 150, 800, 600, 0, 0, 0, 0);
        sprintf(s, "\"%s\" b %u", self, (unsigned)(ULONG_PTR)w); CreateProcessA(0, s, 0, 0, 0, 0, 0, 0, &si, &pi);
    }
    else child = w = CreateWindowExA(0, "hpb", "", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 20, 20, 500, 260, (HWND)(ULONG_PTR)strtoul(v[2], 0, 10), 0, 0, 0);
    while (GetMessageA(&m, 0, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageA(&m); } return 0;
}
