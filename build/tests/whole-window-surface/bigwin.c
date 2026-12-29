/* bigwin W H X Y SECS [popup|layered] : a window with a 100-pixel grid; tells its rects. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void draw( HDC dc, RECT r ) { int i; HBRUSH red = CreateSolidBrush( RGB(255,0,0) ), blue = CreateSolidBrush( RGB(0,0,255) ); FillRect( dc, &r, GetStockObject( WHITE_BRUSH ) );
  for (i = 100; i < r.right; i += 100) { RECT l = { i, 0, i + 1, r.bottom }; FillRect( dc, &l, red ); }
  for (i = 100; i < r.bottom; i += 100) { RECT l = { 0, i, r.right, i + 1 }; FillRect( dc, &l, blue ); } DeleteObject( red ); DeleteObject( blue ); }
static LRESULT CALLBACK proc( HWND h, UINT m, WPARAM w, LPARAM l )
{
    if (m == WM_PAINT) { PAINTSTRUCT ps; RECT r; HDC dc = BeginPaint( h, &ps ); GetClientRect( h, &r ); draw( dc, r ); EndPaint( h, &ps ); return 0; }
    if (m == WM_GETMINMAXINFO) { MINMAXINFO *mm = (MINMAXINFO *)l; mm->ptMaxTrackSize.x = mm->ptMaxTrackSize.y = 30000; return 0; }
    if (m == WM_TIMER) { if (w == 1) PostQuitMessage( 0 ); else { KillTimer( h, 2 ); SetWindowPos( h, 0, atoi(getenv("MX")), atoi(getenv("MY")), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE ); InvalidateRect( h, 0, 0 ); } return 0; }
    return DefWindowProcA( h, m, w, l );
}
int main( int c, char **v )
{
    WNDCLASSA wc = { 0, proc, 0, 0, 0, 0, 0, 0, 0, "bigwin" }; MSG m; HWND h; RECT r, k; int W = atoi(v[1]), H = atoi(v[2]), X = atoi(v[3]), Y = atoi(v[4]); const char *k6 = c > 6 ? v[6] : "";
    SetProcessDpiAwarenessContext( DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 ); wc.hCursor = LoadCursor( 0, IDC_ARROW ); RegisterClassA( &wc );
    h = CreateWindowExA( !strcmp( k6, "layered" ) ? WS_EX_LAYERED : 0, "bigwin", "bigwin", *k6 ? WS_POPUP : WS_OVERLAPPEDWINDOW, X, Y, W, H, 0, 0, 0, 0 );
    if (!strcmp( k6, "layered" )) { HDC s = GetDC( 0 ), d = CreateCompatibleDC( s ); BITMAPINFO bi = {{ sizeof(bi.bmiHeader), W, -H, 1, 32 }}; DWORD *b; HBITMAP bm = CreateDIBSection( s, &bi, 0, (void **)&b, 0, 0 ); RECT q = { 0, 0, W, H }; POINT z = {0}; SIZE sz = { W, H }; BLENDFUNCTION bf = { 0, 0, 255, 1 }; int i;
        SelectObject( d, bm ); draw( d, q ); GdiFlush(); for (i = 0; i < W * H; i++) b[i] |= 0xff000000; UpdateLayeredWindow( h, s, 0, &sz, d, &z, 0, &bf, ULW_ALPHA ); }
    ShowWindow( h, SW_SHOW ); SetTimer( h, 1, atoi(v[5]) * 1000, 0 ); if (getenv( "MX" )) SetTimer( h, 2, 1500, 0 );
    GetWindowRect( h, &r ); GetClientRect( h, &k ); printf( "window %ld,%ld %ldx%ld client %ldx%ld screen %dx%d\n", r.left, r.top, r.right - r.left, r.bottom - r.top, k.right, k.bottom, GetSystemMetrics( SM_CXVIRTUALSCREEN ), GetSystemMetrics( SM_CYVIRTUALSCREEN ) ); fflush( stdout );
    while (GetMessageA( &m, 0, 0, 0 )) { TranslateMessage( &m ); DispatchMessageA( &m ); } return 0;
}
