/* lk VARIANT SECONDS [w h] [threads]: creates and destroys windows over and over; one line of counts every 10 s.
 * VARIANT: none | nodraw | gdi | resize | layered | alpha | popup | owned | child | hide | keep (one window, drawn over and over)
 * | icon (one window, WM_SETICON over and over) | thread (threads that end without destroying their window). The free GDI handles are counted at the start and at the end. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char *V; static int W, H; static volatile LONG stop, made; static HWND own;
static LRESULT CALLBACK wp( HWND h, UINT m, WPARAM w, LPARAM l ) { if (m == WM_ERASEBKGND) return 1; if (m == WM_PAINT) { ValidateRect( h, 0 ); return 0; } return DefWindowProcA( h, m, w, l ); }
static void pump( DWORD ms ) { DWORD e = GetTickCount() + ms; MSG m; do { while (PeekMessageA( &m, 0, 0, 0, PM_REMOVE )) DispatchMessageA( &m ); if (ms) Sleep( 5 ); } while ((int)(e - GetTickCount()) > 0); }
static void fill( HWND h, int n ) { HDC dc = GetDC( h ); RECT r; GetClientRect( h, &r ); if (!dc) return; SetDCBrushColor( dc, n & 1 ? RGB( 200, 40, 40 ) : RGB( 40, 200, 40 ) ); FillRect( dc, &r, GetStockObject( DC_BRUSH ) ); GdiFlush(); ReleaseDC( h, dc ); }
static void alpha( HWND h, int n )
{
    HDC s = GetDC( 0 ), m = CreateCompatibleDC( s ); BITMAPINFO bi = { { sizeof(bi.bmiHeader), W, -H, 1, 32 } }; void *b; HBITMAP bm = CreateDIBSection( m, &bi, 0, &b, 0, 0 ), o = SelectObject( m, bm ); SIZE z = { W, H }; POINT p = { 0, 0 }; BLENDFUNCTION f = { 0, 0, 255, AC_SRC_ALPHA };
    memset( b, n & 1 ? 0x80 : 0xff, W * H * 4 ); UpdateLayeredWindow( h, s, 0, &z, m, &p, 0, &f, ULW_ALPHA ); SelectObject( m, o ); DeleteObject( bm ); DeleteDC( m ); ReleaseDC( 0, s );
}
/* free GDI handles: create brushes until it fails */
static HGDIOBJ probe[70000];
static int gdi_free(void) { int i, n = 0; while (n < 70000 && (probe[n] = CreateHatchBrush( HS_CROSS, n ))) n++; for (i = 0; i < n; i++) DeleteObject( probe[i] ); return n; }
/* a thread that makes a window with properties and ends without destroying it */
static DWORD WINAPI thr( void *p ) { HWND h = CreateWindowA( "lk", "lk", WS_POPUP, 40, 60, 100, 100, 0, 0, 0, 0 ); char n[60]; int i; for (i = 0; i < 8; i++) { sprintf( n, "a property with a rather long name, number %d", i ); SetPropA( h, n, (HANDLE)1 ); GetPropA( h, n ); } return 0; }
static DWORD WINAPI run( void *p )
{
    int i = (int)(INT_PTR)p, n = 0; srand( 77 + i );
    if (!strcmp( V, "keep" )) { HWND h = CreateWindowA( "lk", "lk", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40 + 200 * i, 60, W, H, 0, 0, 0, 0 ); while (!stop) { fill( h, n++ ); pump( 20 ); InterlockedIncrement( &made ); } DestroyWindow( h ); return 0; }
    if (!strcmp( V, "icon" ))
    {
        HWND h = CreateWindowA( "lk", "lk", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 60, W, H, 0, 0, 0, 0 ); HICON ic[2] = { LoadIconA( 0, (char *)IDI_ERROR ), LoadIconA( 0, (char *)IDI_INFORMATION ) };
        while (!stop) { SendMessageA( h, WM_SETICON, ICON_BIG, (LPARAM)ic[n++ & 1] ); pump( 1 ); InterlockedIncrement( &made ); } DestroyWindow( h ); return 0;
    }
    if (!strcmp( V, "thread" )) { while (!stop) { HANDLE t = CreateThread( 0, 0, thr, 0, 0, 0 ); WaitForSingleObject( t, 5000 ); CloseHandle( t ); InterlockedIncrement( &made ); Sleep( 5 ); } return 0; }
    while (!stop)
    {
        DWORD st = WS_OVERLAPPEDWINDOW, ex = 0; HWND h, par = 0; int vis = strcmp( V, "none" ), w = W, hh = H;
        if (!strcmp( V, "popup" )) { st = WS_POPUP; ex = WS_EX_TOOLWINDOW | WS_EX_TOPMOST; }
        if (!strcmp( V, "owned" )) { st = WS_POPUP | WS_CAPTION; par = own; }
        if (!strcmp( V, "child" )) { st = WS_CHILD; par = own; }
        if (!strcmp( V, "layered" ) || !strcmp( V, "alpha" )) { st = WS_POPUP; ex = WS_EX_LAYERED; }
        if (!strcmp( V, "resize" )) { w = 300 + rand() % 500; hh = 300 + rand() % 400; }
        h = CreateWindowExA( ex, strcmp( V, "nodraw" ) ? "lk" : "lkn", "lk", st, 40 + 200 * i, 60 + 60 * i, w, hh, par, 0, 0, 0 );
        if (!h) { printf( "no window %lu\n", GetLastError() ); fflush( stdout ); return 1; }
        if (!strcmp( V, "layered" )) SetLayeredWindowAttributes( h, 0, 200, LWA_ALPHA );
        if (!strcmp( V, "alpha" )) alpha( h, n );
        if (vis) ShowWindow( h, st & WS_POPUP ? SW_SHOWNA : SW_SHOW );
        pump( vis ? 30 : 0 );
        if (vis && strcmp( V, "nodraw" )) { if (!strcmp( V, "alpha" )) alpha( h, ++n ); else fill( h, n++ ); }
        if (!strcmp( V, "resize" )) { SetWindowPos( h, 0, 0, 0, 300 + rand() % 900, 300 + rand() % 500, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE ); pump( 20 ); fill( h, n++ ); }
        if (!strcmp( V, "hide" )) { ShowWindow( h, SW_HIDE ); pump( 15 ); ShowWindow( h, SW_SHOWNA ); }
        if (vis) pump( 20 ); else Sleep( 5 );
        DestroyWindow( h ); InterlockedIncrement( &made ); if (vis) pump( 5 );
    }
    return 0;
}
int main( int c, char **v )
{
    int secs = atoi( v[2] ), nt = c > 5 ? atoi( v[5] ) : 1, i; HANDLE th[8]; WNDCLASSA wc = { 0 }; DWORD t0 = GetTickCount(), next = 0;
    V = v[1]; W = c > 3 ? atoi( v[3] ) : 600; H = c > 4 ? atoi( v[4] ) : 400;
    wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "lk"; wc.hbrBackground = GetStockObject( GRAY_BRUSH ); RegisterClassA( &wc ); wc.lpfnWndProc = wp; wc.lpszClassName = "lkn"; wc.hbrBackground = 0; RegisterClassA( &wc );
    if (!strcmp( V, "owned" ) || !strcmp( V, "child" )) { own = CreateWindowA( "lk", "owner", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 20, 40, 900, 700, 0, 0, 0, 0 ); pump( 300 ); }
    printf( "gdi handles free %d\n", gdi_free() ); fflush( stdout );
    for (i = 0; i < nt; i++) th[i] = CreateThread( 0, 0, run, (void *)(INT_PTR)i, 0, 0 );
    while (GetTickCount() - t0 < secs * 1000u) { if (GetTickCount() - t0 >= next) { DWORD hc = 0; GetProcessHandleCount( GetCurrentProcess(), &hc ); printf( "t %lu made %ld handles %lu gdi %lu user %lu\n", (GetTickCount() - t0) / 1000, made, hc, GetGuiResources( GetCurrentProcess(), 0 ), GetGuiResources( GetCurrentProcess(), 1 ) ); fflush( stdout ); next += 10000; } if (own) pump( 50 ); else Sleep( 50 ); }
    stop = 1; for (i = 0; i < 100 && WaitForMultipleObjects( nt, th, TRUE, 0 ) == WAIT_TIMEOUT; i++) pump( 50 );
    printf( "gdi handles free %d\n", gdi_free() ); printf( "end made %ld\n", made ); return 0;
}
