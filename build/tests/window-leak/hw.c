/* hw [N] [icon]: is a window known by one handle value? Creates and destroys N hidden windows (or N icons and then a few windows) and compares CreateWindow's result
 * with the handle its window procedure gets, and with what GetAncestor, FindWindow, GetWindow, GetParent and SetWindowPos' messages say. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static HWND inproc; static int moved; static HWND movedw;
static LRESULT CALLBACK wp( HWND h, UINT m, WPARAM w, LPARAM l ) { if (m == WM_CREATE) inproc = h; if (m == WM_WINDOWPOSCHANGED) { moved++; movedw = ((WINDOWPOS *)l)->hwnd; inproc = h; } return DefWindowProcA( h, m, w, l ); }
int main( int c, char **v )
{
    int i, n = c > 1 ? atoi( v[1] ) : 40000, bad[6] = { 0 }, first = 0, icon = c > 2; HWND h = 0, t; WNDCLASSA wc = { 0 }; wc.lpfnWndProc = wp; wc.lpszClassName = "hw"; RegisterClassA( &wc );
    if (icon) { BYTE a[128] = { 0 }; for (i = 0; i < n; i++) DestroyIcon( CreateIcon( 0, 32, 32, 1, 1, a, a ) ); n = 200; }
    for (i = 0; i < n; i++)
    {
        int b = 0; h = CreateWindowA( "hw", "hw-title", WS_POPUP, 10, 10, 50, 50, 0, 0, 0, 0 ); if (!h) { printf( "no window at %d, error %lu\n", i, GetLastError() ); break; }
        if (inproc != h) { bad[0]++; b = 1; }
        if (GetAncestor( h, GA_ROOT ) != h) { bad[1]++; b = 1; }
        if (FindWindowA( "hw", "hw-title" ) != h) { bad[2]++; b = 1; }
        t = CreateWindowA( "hw", "child", WS_CHILD, 0, 0, 5, 5, h, 0, 0, 0 ); if (GetParent( t ) != h) { bad[3]++; b = 1; } if (GetWindow( h, GW_CHILD ) != t) { bad[4]++; b = 1; } DestroyWindow( t );
        SetWindowPos( h, 0, 20, 20, 60, 60, SWP_NOACTIVATE | SWP_NOZORDER ); if (inproc != h || movedw != h) { bad[5]++; b = 1; }
        if (b && !first) { first = i + 1; printf( "first difference at window %d: CreateWindow %p, window procedure %p, WINDOWPOS %p\n", i + 1, h, inproc, movedw ); }
        DestroyWindow( h );
    }
    printf( "%d-bit, windows %d, last handle %p, different: window procedure %d, GetAncestor %d, FindWindow %d, GetParent %d, GetWindow %d, WM_WINDOWPOSCHANGED %d\n", (int)sizeof(void *) * 8, i, h, bad[0], bad[1], bad[2], bad[3], bad[4], bad[5] ); return 0;
}
