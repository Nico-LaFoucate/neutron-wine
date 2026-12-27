/* bw2 KIND W H X Y : window with a decodable 100 px pattern (R = 60 + column, G = 60 + row, B 200/120); commands on stdin */
#define _WIN32_WINNT 0x0a00
#include <windows.h>
#include <psapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int mx = -1, my = -1, W, H; static char kind[32]; static HWND wnds[64]; static int nw;
static void pat( HDC dc, RECT c, RECT u ) { int i, j; for (j = u.top / 100; j * 100 < u.bottom && j * 100 < c.bottom; j++) for (i = u.left / 100; i * 100 < u.right && i * 100 < c.right; i++) {
  RECT r = { i * 100, j * 100, i * 100 + 100, j * 100 + 100 }; SetDCBrushColor( dc, RGB( 60 + i, 60 + j, (i + j) & 1 ? 120 : 200 ) ); FillRect( dc, &r, GetStockObject( DC_BRUSH ) ); } }
static double now(void) { LARGE_INTEGER a, f; QueryPerformanceCounter( &a ); QueryPerformanceFrequency( &f ); return a.QuadPart * 1000. / f.QuadPart; }
static double cpu(void) { FILETIME a, b, k, u; GetProcessTimes( GetCurrentProcess(), &a, &b, &k, &u ); return (k.dwLowDateTime + u.dwLowDateTime) / 1e4; }
static LRESULT CALLBACK proc( HWND h, UINT m, WPARAM w, LPARAM l )
{
    switch (m) {
    case WM_PAINT: { PAINTSTRUCT ps; RECT r; HDC dc = BeginPaint( h, &ps ); GetClientRect( h, &r ); pat( dc, r, ps.rcPaint ); EndPaint( h, &ps ); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: mx = (short)LOWORD(l); my = (short)HIWORD(l); return 0;
    case WM_NCMOUSEMOVE: { POINT p = { (short)LOWORD(l), (short)HIWORD(l) }; ScreenToClient( h, &p ); mx = p.x; my = p.y; break; }
    case WM_GETMINMAXINFO: ((MINMAXINFO *)l)->ptMaxTrackSize.x = ((MINMAXINFO *)l)->ptMaxTrackSize.y = 32000; return 0;
    case WM_DPICHANGED: if (getenv( "DPIC" )) { RECT *r = (RECT *)l; SetWindowPos( h, 0, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE ); } return 0;
    }
    return DefWindowProcA( h, m, w, l );
}
static void ulw( HWND h, int X, int Y ) { HDC s = GetDC( 0 ), d = CreateCompatibleDC( s ); BITMAPINFO bi = {{ sizeof(bi.bmiHeader), W, -H, 1, 32 }}; DWORD *b = 0; HBITMAP bm = CreateDIBSection( s, &bi, 0, (void **)&b, 0, 0 ); RECT q = { 0, 0, W, H }; POINT z = {0}, at = { X, Y }; SIZE sz = { W, H }; BLENDFUNCTION bf = { 0, 0, 255, 1 }; int x, y; HGDIOBJ o; BOOL ok;
    if (!b) { printf( "ULW no dib\n" ); return; } o = SelectObject( d, bm ); pat( d, q, q ); GdiFlush(); for (y = 0; y < H; y++) for (x = 0; x < W; x++) b[(size_t)y * W + x] = (x / 100 % 5 == 3 && y / 100 % 5 == 3) ? 0 : b[(size_t)y * W + x] | 0xff000000;
    ok = UpdateLayeredWindow( h, s, &at, &sz, d, &z, 0, &bf, ULW_ALPHA ); printf( "ULW %d err %lu\n", ok, ok ? 0 : GetLastError() ); SelectObject( d, o ); DeleteObject( bm ); DeleteDC( d ); ReleaseDC( 0, s ); }
static HWND make( int X, int Y, HWND owner )
{
    DWORD st = WS_OVERLAPPEDWINDOW, ex = 0; HWND h; double t = now();
    if (strcmp( kind, "over" )) st = WS_POPUP;
    if (!strcmp( kind, "ulw" ) || !strcmp( kind, "lwa" )) ex |= WS_EX_LAYERED;
    if (!strcmp( kind, "tool" ) || !strcmp( kind, "owned" )) ex |= WS_EX_TOOLWINDOW;
    h = CreateWindowExA( ex, "bw2", nw ? "bw2-more" : "bw2", st, X, Y, W, H, owner, 0, 0, 0 );
    if (!strcmp( kind, "ulw" )) ulw( h, X, Y );
    if (!strcmp( kind, "lwa" )) SetLayeredWindowAttributes( h, 0, 255, LWA_ALPHA );
    if (!strcmp( kind, "shape" )) { HRGN a = CreateRectRgn( 0, 0, W, H ), b = CreateRectRgn( 300, 300, 400, 400 ), c = CreateEllipticRgn( W - 800, H - 800, W - 400, H - 400 ); CombineRgn( a, a, b, RGN_DIFF ); CombineRgn( a, a, c, RGN_DIFF ); SetWindowRgn( h, a, TRUE ); }
    ShowWindow( h, strcmp( kind, "over" ) ? SW_SHOWNA : SW_SHOW ); UpdateWindow( h ); GdiFlush(); printf( "MADE %p %.1f ms\n", h, now() - t ); fflush( stdout ); wnds[nw++] = h; return h;
}
static BOOL CALLBACK mon( HMONITOR m, HDC dc, RECT *r, LPARAM l ) { printf( "MON %ld,%ld %ldx%ld | ", r->left, r->top, r->right - r->left, r->bottom - r->top ); return TRUE; }
static DWORD CALLBACK rd( void *a ) { char b[200]; while (fgets( b, sizeof(b), stdin )) PostMessageA( a, WM_APP, 0, (LPARAM)strdup( b ) ); PostMessageA( a, WM_APP, 1, 0 ); return 0; }
static void cmd( char *s )
{
    HWND h = wnds[0]; int a = 0, b = 0, c = 0, d = 0, i; char v[32] = ""; double t = now(), u = cpu(); sscanf( s, "%31s %d %d %d %d", v, &a, &b, &c, &d );
    if (!strcmp( v, "info" )) { RECT r, k; POINT p = {0}; PROCESS_MEMORY_COUNTERS pm = { sizeof(pm) }; GetWindowRect( h, &r ); GetClientRect( h, &k ); ClientToScreen( h, &p ); GetProcessMemoryInfo( GetCurrentProcess(), &pm, sizeof(pm) );
        printf( "INFO win %ld %ld %ld %ld client %ld %ld %ld %ld mouse %d %d dpi %u zoomed %d vis %d ws %lu\n", r.left, r.top, r.right - r.left, r.bottom - r.top, p.x, p.y, k.right, k.bottom, mx, my, GetDpiForWindow( h ), IsZoomed( h ), IsWindowVisible( h ), (unsigned long)(pm.WorkingSetSize >> 20) ); }
    else if (!strcmp( v, "mon" )) { EnumDisplayMonitors( 0, 0, mon, 0 ); printf( "virt %d %d %d %d\n", GetSystemMetrics( 76 ), GetSystemMetrics( 77 ), GetSystemMetrics( 78 ), GetSystemMetrics( 79 ) ); }
    else if (!strcmp( v, "pos" )) { SetWindowPos( h, 0, a, b, c, d, SWP_NOZORDER | SWP_NOACTIVATE | (c ? 0 : SWP_NOSIZE) ); if (!strcmp( kind, "ulw" ) && c) { W = c; H = d; ulw( h, a, b ); } printf( "POS %.1f ms\n", now() - t ); }
    else if (!strcmp( v, "show" )) { ShowWindow( h, a ); printf( "SHOW %d\n", a ); }
    else if (!strcmp( v, "more" )) { make( a, b, 0 ); }
    else if (!strcmp( v, "owned" )) { W = c; H = d; strcpy( kind, "owned" ); make( a, b, h ); }
    else if (!strcmp( v, "paint" )) { for (i = 0; i < a; i++) { RedrawWindow( h, 0, 0, RDW_INVALIDATE | RDW_UPDATENOW ); GdiFlush(); { MSG m; while (PeekMessageA( &m, 0, 0, 0, PM_REMOVE )) DispatchMessageA( &m ); } } printf( "PAINT %d wall %.1f cpu %.1f ms each\n", a, (now() - t) / a, (cpu() - u) / a ); }
    else if (!strcmp( v, "dot" )) { for (i = 0; i < a; i++) { HDC dc = GetDC( h ); RECT r = { b, c, b + 60, c + 60 }; SetDCBrushColor( dc, i & 1 ? RGB( 0, 0, 0 ) : RGB( 255, 255, 255 ) ); FillRect( dc, &r, GetStockObject( DC_BRUSH ) ); ReleaseDC( h, dc ); GdiFlush(); { MSG m; while (PeekMessageA( &m, 0, 0, 0, PM_REMOVE )) DispatchMessageA( &m ); } Sleep( 10 ); } printf( "DOT %d wall %.2f cpu %.2f ms each (10 ms sleep in it)\n", a, (now() - t) / a, (cpu() - u) / a ); }
    else if (!strcmp( v, "pix" )) { HDC dc = GetDC( h ); printf( "PIX %06lx\n", GetPixel( dc, a, b ) ); ReleaseDC( h, dc ); }
    else if (!strcmp( v, "inval" )) { InvalidateRect( h, 0, 0 ); printf( "INVAL\n" ); }
    else if (!strcmp( v, "menu" )) { HMENU m = CreatePopupMenu(); for (i = 0; i < a; i++) AppendMenuA( m, 0, i + 1, "menu item with some text in it" ); printf( "MENU\n" ); fflush( stdout ); SetForegroundWindow( h ); TrackPopupMenu( m, 0, b, c, 0, h, 0 ); }
    fflush( stdout );
}
int main( int c, char **v )
{
    WNDCLASSA wc = { 0, proc, 0, 0, 0, 0, 0, 0, 0, "bw2" }; MSG m; const char *aw = getenv( "AW" ); HWND ctl;
    SetProcessDpiAwarenessContext( aw && aw[0] == 'u' ? DPI_AWARENESS_CONTEXT_UNAWARE : aw && aw[0] == 's' ? DPI_AWARENESS_CONTEXT_SYSTEM_AWARE : DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 );
    strcpy( kind, v[1] ); W = atoi( v[2] ); H = atoi( v[3] ); wc.hCursor = LoadCursor( 0, IDC_ARROW ); RegisterClassA( &wc ); ctl = CreateWindowExA( 0, "static", "", 0, 0, 0, 0, 0, HWND_MESSAGE, 0, 0, 0 );
    make( atoi( v[4] ), atoi( v[5] ), 0 ); CloseHandle( CreateThread( 0, 0, rd, ctl, 0, 0 ) );
    SetWindowLongPtrA( ctl, GWLP_WNDPROC, (LONG_PTR)proc );
    while (GetMessageA( &m, 0, 0, 0 )) { if (m.hwnd == ctl && m.message == WM_APP) { if (m.wParam) break; cmd( (char *)m.lParam ); free( (char *)m.lParam ); continue; } TranslateMessage( &m ); DispatchMessageA( &m ); }
    return 0;
}
