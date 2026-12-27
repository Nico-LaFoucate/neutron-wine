/* xg2.c -- process B paints with GDI into windows of process A. xg2.exe a B.EXE [ms] | xg2.exe b h1 .. h7 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#define N 7
static HWND w[N], kid; static int n4;
static void fill(HDC dc, int l, int t, int r, int b, COLORREF c) { RECT q = {l, t, r, b}; HBRUSH h = CreateSolidBrush(c); FillRect(dc, &q, h); DeleteObject(h); }
static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM a, LPARAM l)
{
    if (m == WM_ERASEBKGND) { RECT r; GetClientRect(h, &r); fill((HDC)a, 0, 0, r.right, r.bottom, GetWindowLongPtrA(h, GWLP_USERDATA)); return 1; }
    return DefWindowProcA(h, m, a, l);
}
static LRESULT CALLBACK kp(HWND h, UINT m, WPARAM a, LPARAM l)
{
    if (m == WM_PAINT) { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); fill(dc, 0, 0, 1000, 1000, RGB(255, 0, 255)); EndPaint(h, &ps); return 0; }
    return DefWindowProcA(h, m, a, l);
}
static HWND mk(int i, int x, int y, int cx, int cy, DWORD style, COLORREF c)
{
    HWND h = CreateWindowExA(WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, "xg2", "xg2", WS_POPUP | style, x, y, cx, cy, 0, 0, 0, 0);
    SetWindowLongPtrA(h, GWLP_USERDATA, c); ShowWindow(h, SW_SHOWNOACTIVATE); UpdateWindow(h); return h;
}
static void pump(DWORD ms) { MSG m; DWORD t = GetTickCount(); while (GetTickCount() - t < ms) { while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); MsgWaitForMultipleObjects(0, 0, 0, 10, QS_ALLINPUT); } }
int main(int c, char **v)
{
    WNDCLASSA wc = {0}; int i; HDC dc, held;
    setvbuf(stdout, 0, _IONBF, 0);
    wc.lpfnWndProc = v[1][0] == 'b' ? kp : wp; wc.lpszClassName = v[1][0] == 'b' ? "xgk" : "xg2"; RegisterClassA(&wc);
    if (v[1][0] == 'b')
    {
        LARGE_INTEGER t0, t1, f; DWORD t; int k = 0;
        for (i = 0; i < N; i++) w[i] = (HWND)(ULONG_PTR)strtoul(v[2 + i], 0, 10);
        /* 0: whole window */
        QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0); dc = GetDC(w[0]); QueryPerformanceCounter(&t1);
        printf("first GetDC %.2f ms, GetPixel before %08lx (want 0000c000)\n", (t1.QuadPart - t0.QuadPart) * 1e3 / f.QuadPart, GetPixel(dc, 50, 50));
        fill(dc, 0, 0, 1000, 1000, RGB(255, 0, 0)); printf("GetPixel after %08lx (want 000000ff)\n", GetPixel(dc, 50, 50)); ReleaseDC(w[0], dc);
        QueryPerformanceCounter(&t0); for (i = 0; i < 1000; i++) { dc = GetDC(w[0]); fill(dc, 0, 0, 10, 10, RGB(255, 0, 0)); ReleaseDC(w[0], dc); } QueryPerformanceCounter(&t1);
        printf("GetDC+fill+ReleaseDC %.1f us\n", (t1.QuadPart - t0.QuadPart) * 1e3 / f.QuadPart);
        /* 1: parent with a child in it (WS_CLIPCHILDREN), then half of the child */
        dc = GetDC(w[1]); fill(dc, 0, 0, 1000, 1000, RGB(255, 0, 0)); ReleaseDC(w[1], dc);
        { HWND k1 = GetWindow(w[1], GW_CHILD); dc = GetDC(k1); fill(dc, 0, 0, 40, 1000, RGB(0, 0, 255)); ReleaseDC(k1, dc); }
        /* 2: two corners in one DC, the middle stays the owner's */
        dc = GetDC(w[2]); fill(dc, 0, 0, 20, 20, RGB(255, 0, 0)); fill(dc, 180, 80, 200, 100, RGB(255, 0, 0)); ReleaseDC(w[2], dc);
        /* 3: a DC that is never released, no messages: GdiFlush */
        held = GetDC(w[3]); fill(held, 0, 0, 1000, 1000, RGB(255, 0, 0)); GdiFlush();
        /* 5: a child window of this process in a window of the other one */
        kid = CreateWindowExA(0, "xgk", "", WS_CHILD | WS_VISIBLE, 40, 20, 100, 60, w[5], 0, 0, 0); printf("child of B in A: %p err %lu\n", kid, GetLastError());
        /* 4: the owner resizes while this process paints; 6 dies meanwhile */
        t = GetTickCount(); held = GetDC(w[6]);
        while (GetTickCount() - t < 4000) { dc = GetDC(w[4]); fill(dc, 0, 0, 2000, 2000, k & 1 ? RGB(255, 255, 0) : RGB(255, 0, 0)); ReleaseDC(w[4], dc); fill(held, 0, 0, 100, 100, RGB(255, 0, 0)); k++; pump(15); }
        dc = GetDC(w[4]); fill(dc, 0, 0, 2000, 2000, RGB(255, 0, 0)); ReleaseDC(w[4], dc);
        printf("painted %d times during the resize; window 6 exists %d\n", k, IsWindow(w[6])); pump(c > 9 ? atoi(v[9]) : 5000); printf("B done\n"); return 0;
    }
    else
    {
        char s[400]; STARTUPINFOA si = {sizeof(si)}; PROCESS_INFORMATION pi; DWORD code = 99, t; int big = 0;
        w[0] = mk(0, 100, 100, 200, 100, 0, RGB(0, 192, 0)); w[1] = mk(1, 400, 100, 200, 100, WS_CLIPCHILDREN, RGB(0, 192, 0));
        { HWND k = CreateWindowExA(0, "xg2", "", WS_CHILD, 50, 25, 100, 50, w[1], 0, 0, 0); SetWindowLongPtrA(k, GWLP_USERDATA, RGB(0, 255, 255)); ShowWindow(k, SW_SHOW); UpdateWindow(k); }
        w[2] = mk(2, 700, 100, 200, 100, 0, RGB(0, 192, 0)); w[3] = mk(3, 1000, 100, 200, 100, 0, RGB(0, 192, 0)); w[4] = mk(4, 100, 300, 200, 100, 0, RGB(0, 192, 0));
        w[5] = mk(5, 1300, 100, 200, 100, WS_CLIPCHILDREN, RGB(0, 192, 0)); w[6] = mk(6, 1600, 100, 200, 100, 0, RGB(0, 192, 0)); pump(1200);
        sprintf(s, "%s b %u %u %u %u %u %u %u", v[2], (UINT)(ULONG_PTR)w[0], (UINT)(ULONG_PTR)w[1], (UINT)(ULONG_PTR)w[2], (UINT)(ULONG_PTR)w[3], (UINT)(ULONG_PTR)w[4], (UINT)(ULONG_PTR)w[5], (UINT)(ULONG_PTR)w[6]);
        if (!CreateProcessA(0, s, 0, 0, 1, 0, 0, 0, &si, &pi)) printf("start failed %lu\n", GetLastError());
        t = GetTickCount();
        while (GetTickCount() - t < 3000) { pump(60); big++; SetWindowPos(w[4], 0, 0, 0, 200 + (big * 37) % 500, 100 + (big * 23) % 300, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); if (big == 15) DestroyWindow(w[6]); }
        SetWindowPos(w[4], 0, 0, 0, 640, 330, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        if (v[3] && v[3][0] == 'x') { printf("A exits\n"); fflush(stdout); ExitProcess(0); }
        while (WaitForSingleObject(pi.hProcess, 0)) pump(100);
        GetExitCodeProcess(pi.hProcess, &code); printf("B exit code %lx\n", code); pump(500);
        dc = GetDC(w[0]); printf("A reads its window after B is gone: %08lx (want 000000ff)\n", GetPixel(dc, 50, 50)); ReleaseDC(w[0], dc);
    }
    return 0;
}
