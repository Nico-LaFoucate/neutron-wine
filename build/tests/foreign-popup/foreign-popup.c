/* foreign-popup.c -- foreign-popup.exe a: a program with a combo box, menu, tooltip, message box, own popup. foreign-popup.exe b HWND KIND: a popup of that window from ANOTHER process.
 * KIND 1 WS_EX_NOACTIVATE + SW_SHOWNOACTIVATE, 2 no style + SW_SHOWNOACTIVATE, 3 SW_SHOW (takes the focus), 4 NOACTIVATE + TOPMOST + LAYERED, 5 captioned, SW_SHOW */
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
static char role; static HWND w, combo, edit, btn, tip, own; static COLORREF col = RGB(255,128,0); static int kind;
static void lg(const char *f, ...) { va_list a; FILE *o = fopen("C:\\foreign-popup\\xp.log", "a"); if (!o) return; fprintf(o, "%c ", role); va_start(a, f); vfprintf(o, f, a); va_end(a); fputc('\n', o); fclose(o); }
static const char *nm(HWND h) { static char b[4][80]; static int n; char c[40] = "none"; DWORD p = 0; n = (n + 1) & 3; if (h) { GetClassNameA(h, c, 40); GetWindowThreadProcessId(h, &p); } sprintf(b[n], "%s%s", c, h && p != GetCurrentProcessId() ? "(other)" : ""); return b[n]; }
static void state(void)
{
    GUITHREADINFO g = {sizeof(g)}; char t[80] = ""; FILE *o = fopen("C:\\foreign-popup\\st.tmp", "w"); POINT p = {0,0}; ClientToScreen(w, &p); GetGUIThreadInfo(0, &g); GetWindowTextA(edit, t, 80);
    fprintf(o, "fg=%s|focus=%s|edit=%s|sel=%d|drop=%d|client=%ld,%ld", nm(GetForegroundWindow()), nm(g.hwndFocus), t, (int)SendMessageA(combo, CB_GETCURSEL, 0, 0), (int)SendMessageA(combo, CB_GETDROPPEDSTATE, 0, 0), p.x, p.y);
    fclose(o); MoveFileExA("C:\\foreign-popup\\st.tmp", "C:\\foreign-popup\\st.txt", MOVEFILE_REPLACE_EXISTING);
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m)
    {
    case WM_ACTIVATE: lg("activate %d", LOWORD(wp)); if (h == w && role == 'a' && LOWORD(wp)) SetFocus(edit); break;
    case WM_SETFOCUS: lg("setfocus"); break;
    case WM_KILLFOCUS: lg("killfocus"); break;
    case WM_COMMAND: if (HIWORD(wp) == EN_KILLFOCUS) lg("edit killfocus"); else if (HIWORD(wp) == EN_SETFOCUS) lg("edit setfocus"); else if (LOWORD(wp) == 7 && !HIWORD(wp)) { lg("button"); lg("msgbox %d", MessageBoxA(h, "an owned dialog", "dialog", MB_OK)); } else if (LOWORD(wp) >= 100 && !HIWORD(wp)) lg("menu %d", LOWORD(wp)); break;
    case WM_CONTEXTMENU: { HMENU mn = CreatePopupMenu(); int i; for (i = 0; i < 5; i++) AppendMenuA(mn, 0, 100 + i, "a menu line"); TrackPopupMenu(mn, 0, (short)LOWORD(lp), (short)HIWORD(lp), 0, h, 0); DestroyMenu(mn); return 0; }
    case WM_LBUTTONDOWN: lg("click %d,%d", (short)LOWORD(lp), (short)HIWORD(lp)); if (role == 'b') { col = RGB(200,0,200); InvalidateRect(h, 0, 1); if (kind == 2) SetFocus(h); } break;
    case WM_CHAR: lg("char %c", (int)wp); break;
    case WM_ERASEBKGND: { RECT r; HBRUSH b = CreateSolidBrush(h == own ? RGB(255,255,0) : role == 'b' ? col : RGB(0,192,255)); GetClientRect(h, &r); FillRect((HDC)wp, &r, b); DeleteObject(b); return 1; }
    case WM_TIMER: if (wp == 1) { FILE *f = fopen(role == 'a' ? "C:\\foreign-popup\\cmd.txt" : "C:\\foreign-popup\\cmdb.txt", "r"); char b[64] = ""; int k; if (!f) return 0; fgets(b, 64, f); fclose(f); DeleteFileA(role == 'a' ? "C:\\foreign-popup\\cmd.txt" : "C:\\foreign-popup\\cmdb.txt");
        if (!strncmp(b, "state", 5)) state();
        else if (!strncmp(b, "own", 3)) { POINT p = {500, 200}; ClientToScreen(w, &p); own = CreateWindowExA(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | (b[3] == 't' ? WS_EX_TOPMOST : 0), "xp", "", WS_POPUP, p.x, p.y, 200, 100, w, 0, 0, 0); ShowWindow(own, SW_SHOWNOACTIVATE); }
        else if (!strncmp(b, "noown", 5)) DestroyWindow(own);
        else if (sscanf(b, "pop %d", &k) == 1) { char c[80]; STARTUPINFOA si = {sizeof(si)}; PROCESS_INFORMATION pi; sprintf(c, "C:\\foreign-popup\\foreign-popup.exe b %u %d", (unsigned)(ULONG_PTR)w, k); CreateProcessA(0, c, 0, 0, 0, 0, 0, 0, &si, &pi); }
        else if (!strncmp(b, "quit", 4)) DestroyWindow(h); } return 0;
    case WM_DESTROY: if (h != own) PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(h, m, wp, lp);
}
int main(int c, char **v)
{
    WNDCLASSA wc = {0}; MSG m; int i; role = v[1][0]; SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    wc.lpfnWndProc = proc; wc.lpszClassName = role == 'a' ? "xp" : "xpb"; wc.hCursor = LoadCursorA(0, (char *)IDC_ARROW); RegisterClassA(&wc);
    if (role == 'a')
    {
        TTTOOLINFOA ti = {sizeof(ti) - sizeof(void *)}; InitCommonControls();
        w = CreateWindowExA(0, "xp", "xp", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN, 200, 150, 800, 500, 0, 0, 0, 0);
        combo = CreateWindowExA(0, "COMBOBOX", 0, WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 20, 20, 200, 300, w, (HMENU)5, 0, 0); for (i = 0; i < 5; i++) SendMessageA(combo, CB_ADDSTRING, 0, (LPARAM)"an entry"); SendMessageA(combo, CB_SETCURSEL, 0, 0);
        edit = CreateWindowExA(0, "EDIT", 0, WS_CHILD | WS_VISIBLE | WS_BORDER, 300, 20, 200, 26, w, (HMENU)6, 0, 0); btn = CreateWindowExA(0, "BUTTON", "dialog", WS_CHILD | WS_VISIBLE, 550, 20, 120, 40, w, (HMENU)7, 0, 0);
        tip = CreateWindowExA(WS_EX_TOPMOST, TOOLTIPS_CLASSA, 0, WS_POPUP | TTS_ALWAYSTIP, 0, 0, 0, 0, w, 0, 0, 0); ti.uFlags = TTF_SUBCLASS | TTF_IDISHWND; ti.hwnd = w; ti.uId = (UINT_PTR)btn; ti.lpszText = "tooltip of the program"; SendMessageA(tip, TTM_ADDTOOLA, 0, (LPARAM)&ti); SetFocus(edit);
    }
    else
    {
        HWND o = (HWND)(ULONG_PTR)strtoul(v[2], 0, 10); POINT p = {60, 200}; kind = atoi(v[3]); ClientToScreen(o, &p);
        w = CreateWindowExA(kind == 1 ? WS_EX_NOACTIVATE : kind == 4 ? WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_LAYERED : 0, "xpb", "from another process", kind == 5 ? WS_POPUP | WS_CAPTION | WS_SYSMENU : WS_POPUP, p.x, p.y, 240, 150, o, 0, 0, 0);
        if (kind == 4) SetLayeredWindowAttributes(w, 0, 255, LWA_ALPHA); ShowWindow(w, kind == 3 || kind == 5 ? SW_SHOW : SW_SHOWNOACTIVATE); UpdateWindow(w);
    }
    SetTimer(w, 1, 50, 0); while (GetMessageA(&m, 0, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageA(&m); } return 0;
}
