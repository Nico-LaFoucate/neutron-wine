/* regx.c -- regx.exe: the list of windows whose frames another process may publish (dcomp's registry section), without a browser.
 * The program publishes frames itself, as dcomp.dll does, into windows of its own, and looks at what the display driver's reader draws there.
 *   many   100 windows one after the other, each with a frame of another color; the frame must appear in every one of them
 *   reuse  a window is destroyed and windows are made until one has the SAME handle value: a) the new one has a frame of its own, b) it has none
 * Prints the number of 72 MB views in the process as well (VirtualQuery). */
#include <windows.h>
#include <stdio.h>
#define SLOT ((SIZE_T)4096 * 2304 * 4)
struct sh { LONG seq, w, h, active; BYTE px[1]; };
struct reg { LONG count; DWORD hwnds[64]; };
#define BYTES (sizeof(struct sh) + 2 * SLOT)
static HANDLE map; static struct sh *view; static struct reg *reg;
static void pump(int ms) { MSG m; DWORD t = GetTickCount(); do { while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(5); } while (GetTickCount() - t < ms); }
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_ERASEBKGND) { RECT r; HBRUSH b = CreateSolidBrush(RGB(1, 2, 3)); GetClientRect(h, &r); FillRect((HDC)w, &r, b); DeleteObject(b); return 1; }
    return DefWindowProcA(h, m, w, l);
}
static HWND make(BOOL show) { HWND h = CreateWindowExA(WS_EX_NOACTIVATE | WS_EX_TOPMOST, "regx", "regx", WS_POPUP, 200, 200, 120, 90, 0, 0, 0, 0); if (show) { ShowWindow(h, SW_SHOWNOACTIVATE); UpdateWindow(h); } return h; }
/* as neutron_registry_add() in dcomp: a free place, else the place of a window that is gone (switch off: never) */
static int full;
static BOOL add(HWND h)
{
    int i; DWORD v = (DWORD)(ULONG_PTR)h;
    for (i = 0; i < reg->count && i < 64; i++) if (reg->hwnds[i] == v) return TRUE;
    if (i == reg->count && i < 64) { reg->hwnds[i] = v; reg->count++; return TRUE; }
    if (!full) for (i = 0; i < 64; i++) if (!IsWindow((HWND)(ULONG_PTR)reg->hwnds[i])) { reg->hwnds[i] = v; return TRUE; }
    return FALSE;
}
static BOOL publish(HWND h, DWORD color)
{
    char n[64]; int i; DWORD *p;
    sprintf(n, "__neutron_dcomp_px_%08x", (DWORD)(ULONG_PTR)h);
    if (!(map = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, BYTES, n))) return FALSE;
    if (!(view = MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, BYTES))) { CloseHandle(map); return FALSE; }
    add(h); p = (DWORD *)(view->px + (view->active ? 0 : SLOT));
    for (i = 0; i < 120 * 90; i++) p[i] = color;
    view->w = 120; view->h = 90; InterlockedExchange(&view->active, !view->active); InterlockedIncrement(&view->seq);
    return TRUE;
}
static void unpublish(void) { UnmapViewOfFile(view); CloseHandle(map); }
static DWORD look(HWND h) { HDC dc = GetDC(h); COLORREF c = GetPixel(dc, 60, 45); ReleaseDC(h, dc); return (GetRValue(c) << 16) | (GetGValue(c) << 8) | GetBValue(c); }
static int views(void)
{
    MEMORY_BASIC_INFORMATION m; char *p = 0; void *last = 0; SIZE_T size = 0; int n = 0;
    while (VirtualQuery(p, &m, sizeof(m)))
    {
        if (m.State != MEM_FREE && m.AllocationBase == last) size += m.RegionSize; else { size = m.RegionSize; last = m.AllocationBase; }
        if (m.State != MEM_FREE && size >= BYTES && size - m.RegionSize < BYTES && m.Type == MEM_MAPPED) n++;
        if ((char *)m.BaseAddress + m.RegionSize <= p) break;
        p = (char *)m.BaseAddress + m.RegionSize;
    }
    return n;
}
static HWND same(HWND old) /* make windows until one has this handle value */
{
    int i; HWND h;
    for (i = 0; i < 400000; i++) { h = make(FALSE); if (h == old) { printf("handle %p again after %d windows\n", h, i + 1); return h; } DestroyWindow(h); }
    printf("handle %p did not come again\n", old); return 0;
}
int main(int argc, char **argv)
{
    WNDCLASSA wc = {0, proc, 0, 0, 0, 0, 0, 0, 0, "regx"}; int i, bad = 0, first = 0, fail = 0; HWND h, o; DWORD c; char e[8];
    HANDLE r = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(*reg), "__neutron_dcomp_registry"); reg = MapViewOfFile(r, FILE_MAP_WRITE, 0, 0, sizeof(*reg));
    full = GetEnvironmentVariableA("NEUTRON_DCOMP_REGISTRY_REUSE", e, 8) && e[0] == '0';
    setvbuf(stdout, 0, _IONBF, 0); RegisterClassA(&wc);
    if (argc > 1 && !strcmp(argv[1], "many"))
    {
        for (i = 1; i <= 100; i++)
        {
            h = make(TRUE); c = 0x204000 + i * 0x20001; if (!publish(h, c)) { fail++; if (!first) first = i; bad++; DestroyWindow(h); continue; }
            pump(120); if (look(h) != c) { bad++; if (!first) first = i; } if (i == 1 || i == 20 || i == 100) printf("window %d: views %d\n", i, views()); DestroyWindow(h); unpublish();
        }
        pump(200); printf("RESULT many: %d of 100 wrong, first %d, %d without memory, views at the end %d\n", bad, first, fail, views());
    }
    else
    {
        o = make(TRUE); publish(o, 0xc02020); pump(150); i = look(o) == 0xc02020; DestroyWindow(o); unpublish(); pump(100);
        h = same(o); if (!h) return 1; ShowWindow(h, SW_SHOWNOACTIVATE); UpdateWindow(h); publish(h, 0x20c020); pump(200); c = look(h); printf("RESULT reuse a: first frame %s, own frame of the new window %s (%06lx)\n", i ? "shown" : "MISSING", c == 0x20c020 ? "shown" : "MISSING", c);
        DestroyWindow(h); unpublish(); pump(100); h = same(o); if (!h) return 1; ShowWindow(h, SW_SHOWNOACTIVATE); UpdateWindow(h); pump(700); c = look(h); printf("RESULT reuse b: window without a frame shows %s (%06lx)\n", c == 0x010203 ? "itself" : "AN OLD FRAME", c);
    }
    return 0;
}
