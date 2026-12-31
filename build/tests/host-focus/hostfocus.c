/* hostfocus.exe -- Windows reference probe. Self-stopping (about 8 s), about 45 lines, no paths or names. Moves the mouse for 4 clicks.
   M (frame) > D (child) > Cv (canvas, child); H = WS_POPUP window SetParent'ed under D; a second process owns B (child) under H.
   (The shape of a CEP panel inside an Adobe program.) M and H answer WM_ACTIVATE with 0, without DefWindowProc, as Illustrator does.
   Question 1 (a, b, c): focus in B, H active; now M is activated. Does the focus stay in B or go to M?
   Question 2 (d, e): focus in Cv, M active; click on B. Is H activated or M?
   Control (f): host is WS_CHILD instead: nothing should move out of B. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
enum {M, D, Cv, H, B, X, NW}; static const char *WN[NW] = {"M","D","Cv","H","B","X"};
typedef struct { volatile LONG n; volatile LONG clickfocus; HWND w[NW]; char line[400][110]; } SH;
static SH *sh; static int isB;
static const char *nm(HWND h) { int i; if (!h) return "0"; for (i = 0; i < NW; i++) if (sh->w[i] == h) return WN[i]; return "?"; }
static void lg(const char *f, ...) { va_list a; LONG i = InterlockedIncrement(&sh->n) - 1; if (i >= 400) return; va_start(a, f); vsnprintf(sh->line[i], 109, f, a); va_end(a); }
static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM w, LPARAM l)
{
    const char *n = nm(h);
    switch (m)
    {
    case WM_ACTIVATE: lg("     %-2s ACTIVATE %d other=%s", n, LOWORD(w), nm((HWND)l)); if (h == sh->w[M] || h == sh->w[H]) return 0; break;
    case WM_SETFOCUS: lg("     %-2s SETFOCUS from=%s", n, nm((HWND)w)); break;
    case WM_KILLFOCUS: lg("     %-2s KILLFOCUS to=%s", n, nm((HWND)w)); break;
    case WM_MOUSEACTIVATE: lg("     %-2s MOUSEACTIVATE top=%s", n, nm((HWND)w)); break;
    case WM_LBUTTONDOWN: lg("     %-2s LBUTTONDOWN", n); if (h == sh->w[B] && sh->clickfocus) SetFocus(h); return 0;
    case WM_APP: SetFocus(h); return 0;
    case WM_APP + 1: PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(h, m, w, l);
}
static void pump(DWORD ms) { MSG m; DWORD t = GetTickCount(); while (GetTickCount() - t < ms) { while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(4); } }
static void st(const char *t) { pump(250); lg("  => %s: fg=%s active=%s focus=%s", t, nm(GetForegroundWindow()), nm(GetActiveWindow()), nm(GetFocus())); }
static void click(HWND h)
{
    RECT r; INPUT i[2] = {{0}}; GetWindowRect(h, &r); SetCursorPos((r.left + r.right) / 2, (r.top + r.bottom) / 2); pump(150);
    i[0].type = i[1].type = INPUT_MOUSE; i[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN; i[1].mi.dwFlags = MOUSEEVENTF_LEFTUP; SendInput(1, i, sizeof(INPUT)); pump(60); SendInput(1, i + 1, sizeof(INPUT));
}
static HWND mk(HWND p, DWORD s, int x, int y, int cx, int cy) { return CreateWindowExA(0, "hostfocus", "hostfocus", s | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, x, y, cx, cy, p, 0, 0, 0); }
static void inB(void) { SetForegroundWindow(sh->w[M]); SetFocus(sh->w[Cv]); pump(120); PostMessageA(sh->w[B], WM_APP, 0, 0); st("start, focus put into B"); }
static void inCv(void) { SetForegroundWindow(sh->w[M]); SetFocus(sh->w[Cv]); st("start, focus put into Cv"); }
static int child(const char *map, DWORD ppid)
{
    HANDLE hm = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, map), par = OpenProcess(SYNCHRONIZE, FALSE, ppid); MSG g; DWORD t0 = GetTickCount();
    if (!hm || !par) return 1;
    sh = MapViewOfFile(hm, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SH)); isB = 1; sh->w[B] = mk(sh->w[H], WS_CHILD | WS_VISIBLE, 0, 0, 160, 160);
    while (GetTickCount() - t0 < 30000) { if (MsgWaitForMultipleObjects(1, &par, FALSE, 200, QS_ALLINPUT) == WAIT_OBJECT_0) break; while (PeekMessageA(&g, 0, 0, 0, PM_REMOVE)) { if (g.message == WM_QUIT) goto out; DispatchMessageA(&g); } }
out: DestroyWindow(sh->w[B]); return 0;
}
int main(int argc, char **argv)
{
    char map[64], cmd[MAX_PATH + 128], exe[MAX_PATH]; HANDLE hm; int i; DWORD t; STARTUPINFOA si = {sizeof(si)}; PROCESS_INFORMATION pi; WNDCLASSA wc = {0}; POINT pt;
    wc.lpfnWndProc = wp; wc.hInstance = GetModuleHandleA(0); wc.lpszClassName = "hostfocus"; wc.hCursor = LoadCursor(0, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); RegisterClassA(&wc);
    if (argc == 4 && !strcmp(argv[1], "child")) return child(argv[2], strtoul(argv[3], 0, 10));
    sprintf(map, "hostfocus_%lu", GetCurrentProcessId()); hm = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(SH), map); sh = MapViewOfFile(hm, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SH)); memset(sh, 0, sizeof(SH));
    GetCursorPos(&pt);
    sh->w[M] = mk(0, WS_OVERLAPPEDWINDOW | WS_VISIBLE, 60, 60, 460, 300); sh->w[D] = mk(sh->w[M], WS_CHILD | WS_VISIBLE, 0, 0, 440, 250); sh->w[Cv] = mk(sh->w[D], WS_CHILD | WS_VISIBLE, 0, 0, 200, 240);
    sh->w[H] = mk(0, WS_POPUP, 0, 0, 160, 160); SetParent(sh->w[H], sh->w[D]); SetWindowPos(sh->w[H], 0, 240, 20, 160, 160, SWP_NOACTIVATE | SWP_NOZORDER | SWP_SHOWWINDOW);
    sh->w[X] = mk(0, WS_OVERLAPPEDWINDOW | WS_VISIBLE, 560, 60, 200, 160);
    GetModuleFileNameA(0, exe, MAX_PATH); sprintf(cmd, "\"%s\" child %s %lu", exe, map, GetCurrentProcessId());
    if (!CreateProcessA(exe, cmd, 0, 0, FALSE, 0, 0, 0, &si, &pi)) return 1;
    for (t = GetTickCount(); !sh->w[B] && GetTickCount() - t < 5000;) pump(20);
    if (!sh->w[B]) { printf("hostfocus: no second process\n"); return 1; }
    pump(200); sh->n = 0; lg("hostfocus v1");
    lg("a SetActiveWindow(M)"); inB(); SetActiveWindow(sh->w[M]); st("RESULT a");
    lg("b SetForegroundWindow(M)"); inB(); SetForegroundWindow(sh->w[M]); st("RESULT b");
    lg("c click on Cv"); inB(); click(sh->w[Cv]); st("RESULT c");
    lg("d click on B, B does nothing"); inCv(); click(sh->w[B]); st("RESULT d");
    lg("e click on B, B calls SetFocus(B)"); inCv(); sh->clickfocus = 1; click(sh->w[B]); st("RESULT e1");
    lg("  second click on B"); click(sh->w[B]); st("RESULT e2");
    lg("f host is WS_CHILD, X active, then SetActiveWindow(M)"); SetWindowLongA(sh->w[H], GWL_STYLE, (GetWindowLongA(sh->w[H], GWL_STYLE) & ~WS_POPUP) | WS_CHILD); inB(); SetActiveWindow(sh->w[X]); SetFocus(sh->w[X]); st("X"); inB(); st("RESULT f");
    SetCursorPos(pt.x, pt.y); PostMessageA(sh->w[B], WM_APP + 1, 0, 0); for (t = GetTickCount(); WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT && GetTickCount() - t < 3000;) pump(20);
    for (i = 0; i < sh->n && i < 400; i++) printf("%s\n", sh->line[i]); printf("done\n"); return 0;
}
