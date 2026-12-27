/* FindWindowEx and NtUserBuildHwndList from a window that is not in its parent's Z-order list yet (WM_NCCREATE) or any more
 * (WM_NCDESTROY). unlinked.exe [find|list]. A server without d36 never answers: run it in a prefix of its own. */
#include <windows.h>
#include <stdio.h>
typedef LONG (WINAPI *build_t)( HDESK, HWND, BOOL, BOOL, ULONG, ULONG, HWND *, ULONG * );
static build_t build; static HWND top, first; static int find = 1, list = 1, bad;
static void ask( HWND hwnd, const char *when )
{
    HWND next = 0, got[64]; ULONG size = 0; LONG st = 0; DWORD t = GetTickCount(); unsigned i, seen = 0;
    if (find) { next = FindWindowExA( top, hwnd, NULL, NULL ); printf( "%s find: next %p in %lu ms\n", when, next, GetTickCount() - t ); if (next) bad++; }
    if (list) { t = GetTickCount(); st = build( 0, hwnd, FALSE, FALSE, 0, 64, got, &size ); for (i = 0; !st && i + 1 < size; i++) if (got[i] == hwnd) seen++;
        printf( "%s list: status %lx size %lu in %lu ms\n", when, st, size, GetTickCount() - t ); if (st || seen != 1 || size != 2) bad++; }
    fflush( stdout );
}
static LRESULT CALLBACK proc( HWND hwnd, UINT msg, WPARAM wp, LPARAM lp )
{
    if (first && hwnd != first) { if (msg == WM_NCCREATE) ask( hwnd, "NCCREATE" ); if (msg == WM_NCDESTROY) ask( hwnd, "NCDESTROY" ); }
    return DefWindowProcA( hwnd, msg, wp, lp );
}
int main( int argc, char **argv )
{
    WNDCLASSA wc = {0}; HWND a, b, w; int n = 0;
    if (argc > 1) { find = !strcmp( argv[1], "find" ); list = !strcmp( argv[1], "list" ); }
    build = (build_t)GetProcAddress( LoadLibraryA( "win32u.dll" ), "NtUserBuildHwndList" );
    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleA( NULL ); wc.lpszClassName = "unlinked"; RegisterClassA( &wc );
    SetLastError( 0 );
    top = CreateWindowA( "STATIC", "top", WS_OVERLAPPEDWINDOW, 0, 0, 200, 200, 0, 0, wc.hInstance, 0 );
    first = a = CreateWindowA( "unlinked", "a", WS_CHILD, 0, 0, 10, 10, top, 0, wc.hInstance, 0 ); printf( "a: error %lu\n", GetLastError() ); fflush( stdout );
    b = CreateWindowA( "unlinked", "b", WS_CHILD, 0, 0, 10, 10, top, 0, wc.hInstance, 0 );
    printf( "top %p a %p b %p error %lu desktop %p\n", top, a, b, GetLastError(), GetDesktopWindow() ); fflush( stdout );
    for (w = 0; (w = FindWindowExA( top, w, NULL, NULL )) && n < 10; ) n++;
    printf( "linked windows found %d of 2, first next %d\n", n, FindWindowExA( top, a, NULL, NULL ) == b || FindWindowExA( top, b, NULL, NULL ) == a ); if (n != 2) bad++;
    DestroyWindow( b ); DestroyWindow( top );
    printf( "END wrong %d\n", bad ); return bad;
}
