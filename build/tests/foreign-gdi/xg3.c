/* xg3.c -- lock and lifetime stress: A opens, resizes and destroys windows; 4 threads of B draw into them all the time
 * usage: xg3.exe (starts itself as "xg3.exe b SECONDS") */
#include <windows.h>
#include <stdio.h>
static volatile LONG paints[4], last[4]; static DWORD tend;
static LRESULT CALLBACK proc( HWND h, UINT m, WPARAM w, LPARAM l )
{
    if (m == WM_PAINT) { PAINTSTRUCT ps; HDC dc = BeginPaint( h, &ps ); FillRect( dc, &ps.rcPaint, GetStockObject( LTGRAY_BRUSH )); EndPaint( h, &ps ); return 0; }
    return DefWindowProcA( h, m, w, l );
}
struct find { HWND *list; int n; };
static BOOL CALLBACK find_cb( HWND h, LPARAM l )
{
    struct find *f = (struct find *)l; char name[16]; DWORD pid; GetWindowThreadProcessId( h, &pid );
    if (pid != GetCurrentProcessId() && GetClassNameA( h, name, 16 ) && !strcmp( name, "xg3" )) f->list[f->n++] = h;
    return f->n < 16;
}
static DWORD WINAPI painter( void *arg )
{
    int id = (int)(INT_PTR)arg; HBRUSH br = CreateSolidBrush( RGB( 40 * id, 200, 90 )); RECT rc = {5, 5, 90, 60};
    while ((LONG)(tend - GetTickCount()) > 0)
    {
        HWND list[16]; int n = 0, k; struct find f = {list, 0};
        EnumWindows( find_cb, (LPARAM)&f );   /* not FindWindowEx( after ): that can hang the server */
        for (k = 0; k < f.n; k++)
        {
            HWND h = list[k]; HDC dc = GetDC( h ); if (dc) { FillRect( dc, &rc, br ); if (id == 3) GetPixel( dc, 6, 6 ); ReleaseDC( h, dc ); InterlockedIncrement( &paints[id] ); } n++;
            if (id == 2) { HWND own = CreateWindowExA( 0, "xg3", "b", WS_POPUP, 0, 0, 40, 40, 0, 0, 0, 0 ); DestroyWindow( own ); }
        }
        last[id] = GetTickCount(); if (!n) Sleep( 1 );
    }
    return 0;
}
int main( int argc, char **argv )
{
    WNDCLASSA wc = {0}; MSG msg; int i, round = 0; HWND win[6] = {0};
    wc.lpfnWndProc = proc; wc.lpszClassName = "xg3"; wc.hInstance = GetModuleHandleA( 0 ); RegisterClassA( &wc );
    if (argc > 2)
    {
        HANDLE t[4]; int s = atoi( argv[2] ); DWORD r; tend = GetTickCount() + s * 1000;
        for (i = 0; i < 4; i++) t[i] = CreateThread( 0, 0, painter, (void *)(INT_PTR)i, 0, 0 );
        r = WaitForMultipleObjects( 4, t, TRUE, s * 1000 + 5000 );
        printf( "B paints %ld %ld %ld %ld %s\n", paints[0], paints[1], paints[2], paints[3], r == WAIT_TIMEOUT ? "HUNG" : "ended" ); fflush( stdout );
        ExitProcess( r == WAIT_TIMEOUT );
    }
    char self[MAX_PATH], cmd[400]; STARTUPINFOA si = {sizeof(si)}; PROCESS_INFORMATION pi; DWORD code = 99, maxgap = 0, prev = GetTickCount();
    GetModuleFileNameA( 0, self, MAX_PATH ); sprintf( cmd, "\"%s\" b 12", self ); CreateProcessA( 0, cmd, 0, 0, TRUE, 0, 0, 0, &si, &pi );
    while (WaitForSingleObject( pi.hProcess, 3 ) == WAIT_TIMEOUT)
    {
        i = round++ % 6;
        if (!win[i]) win[i] = CreateWindowExA( 0, "xg3", "a", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 30 + 150 * i, 60, 140, 120, 0, 0, 0, 0 );
        else if (rand() % 4) SetWindowPos( win[i], 0, 0, 0, 130 + rand() % 200, 100 + rand() % 200, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE );
        else { DestroyWindow( win[i] ); win[i] = 0; }
        while (PeekMessageA( &msg, 0, 0, 0, PM_REMOVE )) DispatchMessageA( &msg );
        DWORD now = GetTickCount(); if (now - prev > maxgap) maxgap = now - prev; prev = now;
        if (round > 100000) break;
    }
    GetExitCodeProcess( pi.hProcess, &code ); printf( "A rounds %d longest gap %lu ms, B exit %lu\n", round, maxgap, code ); fflush( stdout ); return code;
}
