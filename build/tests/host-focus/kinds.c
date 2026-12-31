/* kinds.exe -- popup hosts, drop-down lists, owned tool windows: who is active and has the focus after real clicks; compare two builds line by line */
#include <windows.h>
#include <stdio.h>
#include <string.h>
static HWND M, Cv; static int own; static HWND w[12]; static const char *n[12]; static int nw;
static const char *nm(HWND h) { static char b[4][40]; static int k; int i; char c[30]; if (!h) return "0"; for (i = 0; i < nw; i++) if (w[i] == h) return n[i]; k = (k + 1) & 3; GetClassNameA(h, c, 30); sprintf(b[k], "<%s>", c); return b[k]; }
static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM a, LPARAM l) { if (m == WM_LBUTTONDOWN && h != Cv && GetWindowLongA(h, GWLP_USERDATA) == 1) SetFocus(h); if (m == WM_ACTIVATE && GetWindowLongA(h, GWLP_USERDATA) == 2) return 0; return DefWindowProcA(h, m, a, l); }
static void pump(DWORD ms) { MSG m; DWORD t = GetTickCount(); while (GetTickCount() - t < ms) { while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); } Sleep(4); } }
static HWND mk(const char *name, const char *cls, HWND p, DWORD s, DWORD ex, int x, int y, int cx, int cy) { HWND h = CreateWindowExA(ex, cls, name, s, x, y, cx, cy, p, 0, 0, 0); w[nw] = h; n[nw++] = name; if (own && !strcmp(cls, "kinds") && h != Cv && strcmp(name, "Cv") && strcmp(name, "HB")) SetWindowLongPtrA(h, GWLP_USERDATA, 2); return h; }
static void st(const char *t) { pump(250); printf("   %-34s active=%s focus=%s fg=%s\n", t, nm(GetActiveWindow()), nm(GetFocus()), nm(GetForegroundWindow())); }
static void at(int x, int y) { INPUT i[2] = {{0}}; SetCursorPos(x, y); pump(120); i[0].type = i[1].type = INPUT_MOUSE; i[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN; i[1].mi.dwFlags = MOUSEEVENTF_LEFTUP; SendInput(1, i, sizeof(INPUT)); pump(60); SendInput(1, i + 1, sizeof(INPUT)); pump(100); }
static void click(HWND h) { RECT r; GetWindowRect(h, &r); at((r.left + r.right) / 2, (r.top + r.bottom) / 2); }
static void key(WORD vk) { INPUT i[2] = {{0}}; i[0].type = i[1].type = INPUT_KEYBOARD; i[0].ki.wVk = i[1].ki.wVk = vk; i[1].ki.dwFlags = KEYEVENTF_KEYUP; SendInput(2, i, sizeof(INPUT)); pump(120); }
static void begin(const char *t) { printf("%s\n", t); nw = 0; M = mk("M", "kinds", 0, WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN, 0, 60, 60, 640, 420); Cv = mk("Cv", "kinds", M, WS_CHILD | WS_VISIBLE, 0, 0, 0, 200, 380); SetForegroundWindow(M); SetFocus(Cv); pump(250); }
static void end(void) { DestroyWindow(M); pump(100); }
static void combo(HWND p)
{
    RECT r; HWND c = mk("CB", "COMBOBOX", p, WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, 0, p == M ? 250 : 10, 10, 120, 200); COMBOBOXINFO ci = {sizeof(ci)}; int i; for (i = 0; i < 5; i++) SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)(i & 1 ? "one" : "two"));
    GetComboBoxInfo(c, &ci); GetWindowRect(c, &r); at(r.right - 8, r.top + 8); printf("   dropped %d\n", (int)SendMessageA(c, CB_GETDROPPEDSTATE, 0, 0)); st("list open"); key(VK_DOWN); key(VK_DOWN); GetWindowRect(ci.hwndList, &r); at(r.left + 20, r.top + 40);
    printf("   dropped %d chosen %d\n", (int)SendMessageA(c, CB_GETDROPPEDSTATE, 0, 0), (int)SendMessageA(c, CB_GETCURSEL, 0, 0)); st("entry clicked"); key(VK_DOWN); printf("   chosen %d\n", (int)SendMessageA(c, CB_GETCURSEL, 0, 0));
    GetWindowRect(c, &r); at(r.right - 8, r.top + 8); click(Cv); printf("   dropped %d\n", (int)SendMessageA(c, CB_GETDROPPEDSTATE, 0, 0)); st("open again, then click on Cv");
}
static void edit(HWND p, int again) { char t[20]; HWND e = mk("ED", "EDIT", p, WS_CHILD | WS_VISIBLE | WS_BORDER, 0, 10, 10, 120, 24); click(e); st("click on edit"); key('A'); key('B'); GetWindowTextA(e, t, 20); printf("   text %s\n", t); click(Cv); st("click on Cv"); key('C'); GetWindowTextA(e, t, 20); printf("   text %s\n", t); if (again) { click(e); st("edit again"); } }
int main(int argc, char **argv)
{
    WNDCLASSA wc = {0}; HWND h, h2, b; CLIENTCREATESTRUCT cc = {0}; MDICREATESTRUCTA mc = {0}; setvbuf(stdout, 0, _IONBF, 0); own = argc > 1; /* any argument: the windows answer WM_ACTIVATE without DefWindowProc */
    wc.lpfnWndProc = wp; wc.lpszClassName = "kinds"; wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); wc.hCursor = LoadCursor(0, IDC_ARROW); RegisterClassA(&wc);
    begin("1 combobox in the main window"); combo(M); end();
    begin("2 combobox in a child window"); h = mk("H", "kinds", M, WS_CHILD | WS_VISIBLE, 0, 240, 20, 300, 300); combo(h); end();
    begin("3 owned tool window with an edit"); h = mk("H", "kinds", M, WS_POPUP | WS_CAPTION | WS_VISIBLE, WS_EX_TOOLWINDOW, 420, 160, 200, 200); edit(h, 1); DestroyWindow(h); end();
    begin("4 owned WS_EX_NOACTIVATE popup with an edit"); h = mk("H", "kinds", M, WS_POPUP | WS_VISIBLE, WS_EX_NOACTIVATE, 420, 160, 200, 200); edit(h, 1); DestroyWindow(h); end();
    begin("5 owned tool window with a combobox"); h = mk("H", "kinds", M, WS_POPUP | WS_CAPTION | WS_VISIBLE, WS_EX_TOOLWINDOW, 420, 160, 200, 200); combo(h); DestroyWindow(h); end();
    begin("6 child host with an edit"); h = mk("H", "kinds", M, WS_CHILD | WS_VISIBLE, WS_EX_CONTROLPARENT, 240, 20, 300, 300); edit(h, 1); end();
    begin("7 host with WS_POPUP and WS_CHILD, by SetParent"); h = mk("H", "kinds", 0, WS_POPUP, 0, 0, 0, 200, 200); SetWindowLongA(h, GWL_STYLE, WS_POPUP | WS_CHILD); SetParent(h, M); SetWindowPos(h, 0, 240, 20, 300, 300, SWP_NOACTIVATE | SWP_SHOWWINDOW); edit(h, 1); end();
    begin("8 MDI child with an edit"); cc.idFirstChild = 100; h = mk("MC", "MDICLIENT", M, WS_CHILD | WS_VISIBLE, 0, 0, 0, 1, 1); DestroyWindow(h); h = CreateWindowExA(0, "MDICLIENT", 0, WS_CHILD | WS_VISIBLE, 220, 0, 400, 380, M, 0, 0, &cc); w[nw] = h; n[nw++] = "MC";
      mc.szClass = "kinds"; mc.szTitle = "m"; mc.x = 10; mc.y = 10; mc.cx = 260; mc.cy = 200; h2 = (HWND)SendMessageA(h, WM_MDICREATE, 0, (LPARAM)&mc); w[nw] = h2; n[nw++] = "MD"; edit(h2, 1); end();
    begin("9* WS_POPUP host by SetParent, edit"); h = mk("H", "kinds", 0, WS_POPUP, 0, 0, 0, 200, 200); SetParent(h, M); SetWindowPos(h, 0, 240, 20, 300, 300, SWP_NOACTIVATE | SWP_SHOWWINDOW); edit(h, 1); end();
    begin("10* WS_POPUP host by SetParent, combobox"); h = mk("H", "kinds", 0, WS_POPUP, 0, 0, 0, 200, 200); SetParent(h, M); SetWindowPos(h, 0, 240, 20, 300, 300, SWP_NOACTIVATE | SWP_SHOWWINDOW); combo(h); end();
    begin("11* WS_POPUP host in a WS_POPUP host"); h = mk("H", "kinds", 0, WS_POPUP, 0, 0, 0, 200, 200); SetParent(h, M); SetWindowPos(h, 0, 240, 20, 300, 300, SWP_NOACTIVATE | SWP_SHOWWINDOW); b = mk("HB", "kinds", h, WS_CHILD | WS_VISIBLE, 0, 180, 10, 100, 100); SetWindowLongPtrA(b, GWLP_USERDATA, 1);
      h2 = mk("H2", "kinds", 0, WS_POPUP, 0, 0, 0, 200, 200); SetParent(h2, h); SetWindowPos(h2, 0, 0, 0, 160, 160, SWP_NOACTIVATE | SWP_SHOWWINDOW); edit(h2, 1); click(b); st("click on HB"); click(Cv); st("click on Cv"); end();
    begin("12* WS_POPUP + WS_EX_NOACTIVATE host by SetParent, edit"); h = mk("H", "kinds", 0, WS_POPUP, WS_EX_NOACTIVATE, 0, 0, 200, 200); SetParent(h, M); SetWindowPos(h, 0, 240, 20, 300, 300, SWP_NOACTIVATE | SWP_SHOWWINDOW); edit(h, 1); end();
    printf("done\n"); return 0;
}
