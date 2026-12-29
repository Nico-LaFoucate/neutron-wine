/* host.c -- small WebView2 host.
 *   dcw BROWSER-FOLDER|- USERDATA URL SECONDS [transparent] [layered]
 * A window, a WebView2 that fills it, Navigate(URL). Every 100 ms it reads C:\dc\cmd.txt (one command, then deletes it):
 *   size W H | max | mini | rest | hide | show | quit
 * transparent: the host window paints magenta/white stripes and the WebView2 background is transparent.
 * WebView2Loader.dll next to the program. COM interfaces are called through their vtables (WebView2.h order).
 * build: x86_64-w64-mingw32-gcc -O1 -o dcw.exe host.c -lole32 -luser32 -lgdi32 */
#include <windows.h>
#include <stdio.h>

typedef HRESULT (WINAPI *create_env_fn)(LPCWSTR browser, LPCWSTR userdata, void *options, void *handler);
typedef struct handler { void **vtbl; LONG ref; } handler;
#define VT(o) (*(void ***)(o))

static const GUID iid_controller2 = {0xc979903e,0xd4ca,0x4228,{0x92,0xeb,0x47,0xee,0x3f,0xa9,0x6e,0xab}};
static HWND hwnd;
static void *controller, *webview;
static int result = 3, transparent;
static WCHAR url[512];

static HRESULT WINAPI h_qi(handler *h, REFIID riid, void **out) { *out = h; h->ref++; return S_OK; }
static ULONG WINAPI h_addref(handler *h) { return ++h->ref; }
static ULONG WINAPI h_release(handler *h) { return --h->ref; }

static void put_bounds(void)
{
    RECT rc;
    if (!controller) return;
    GetClientRect(hwnd, &rc);
    ((HRESULT (WINAPI *)(void *, RECT))VT(controller)[6])(controller, rc);
}

static HRESULT WINAPI controller_done(handler *h, HRESULT hr, void *ctrl)
{
    printf("controller: hr=%08lx\n", hr); fflush(stdout);
    if (FAILED(hr) || !ctrl) { result = 2; PostQuitMessage(2); return S_OK; }
    controller = ctrl;
    ((ULONG (WINAPI *)(void *))VT(ctrl)[1])(ctrl);
    if (transparent)
    {
        void *c2 = NULL;
        hr = ((HRESULT (WINAPI *)(void *, const GUID *, void **))VT(ctrl)[0])(ctrl, &iid_controller2, &c2);
        if (SUCCEEDED(hr)) hr = ((HRESULT (WINAPI *)(void *, DWORD))VT(c2)[27])(c2, 0); /* put_DefaultBackgroundColor A=0 */
        printf("transparent background: hr=%08lx\n", hr);
    }
    put_bounds();
    ((HRESULT (WINAPI *)(void *, void **))VT(ctrl)[25])(ctrl, &webview);
    if (webview)
    {
        hr = ((HRESULT (WINAPI *)(void *, LPCWSTR))VT(webview)[5])(webview, url);
        printf("Navigate: hr=%08lx\n", hr);
        result = 0;
    }
    fflush(stdout);
    return S_OK;
}
static void *controller_vtbl[] = { h_qi, h_addref, h_release, controller_done };
static handler controller_handler = { controller_vtbl, 1 };

static HRESULT WINAPI env_done(handler *h, HRESULT hr, void *env)
{
    printf("environment: hr=%08lx\n", hr); fflush(stdout);
    if (FAILED(hr) || !env) { result = 1; PostQuitMessage(1); return S_OK; }
    ((HRESULT (WINAPI *)(void *, HWND, void *))VT(env)[3])(env, hwnd, &controller_handler);
    return S_OK;
}
static void *env_vtbl[] = { h_qi, h_addref, h_release, env_done };
static handler env_handler = { env_vtbl, 1 };

/* ICoreWebView2EnvironmentOptions: the browser arguments come from the variable DCW_ARGS */
static const GUID iid_options = {0x2fde08a8,0x1e9a,0x4766,{0x8c,0x05,0x95,0xa9,0xce,0xb9,0xd1,0xc5}};
static HRESULT WINAPI o_qi(handler *h, REFIID riid, void **out)
{
    if (!IsEqualGUID(riid, &IID_IUnknown) && !IsEqualGUID(riid, &iid_options)) { *out = NULL; return E_NOINTERFACE; }
    *out = h; h->ref++; return S_OK;
}
static HRESULT o_str(const WCHAR *s, LPWSTR *out)
{
    if (!(*out = CoTaskMemAlloc((wcslen(s) + 1) * sizeof(WCHAR)))) return E_OUTOFMEMORY;
    wcscpy(*out, s); return S_OK;
}
static HRESULT WINAPI o_args(handler *h, LPWSTR *out)
{
    WCHAR buf[2048];
    if (!GetEnvironmentVariableW(L"DCW_ARGS", buf, 2048)) buf[0] = 0;
    return o_str(buf, out);
}
static HRESULT WINAPI o_empty(handler *h, LPWSTR *out) { return o_str(L"", out); }
static HRESULT WINAPI o_version(handler *h, LPWSTR *out) { return o_str(L"109.0.1518.46", out); }
static HRESULT WINAPI o_put(handler *h, LPCWSTR v) { return S_OK; }
static HRESULT WINAPI o_getbool(handler *h, BOOL *v) { *v = FALSE; return S_OK; }
static HRESULT WINAPI o_putbool(handler *h, BOOL v) { return S_OK; }
static void *options_vtbl[] = { o_qi, h_addref, h_release, o_args, o_put, o_empty, o_put, o_version, o_put, o_getbool, o_putbool };
static handler options = { options_vtbl, 1 };

static void poll_command(void)
{
    FILE *f = fopen("C:\\dc\\cmd.txt", "r");
    char buf[64] = {0};
    int w, h;
    if (!f) return;
    fgets(buf, sizeof(buf), f); fclose(f);
    DeleteFileA("C:\\dc\\cmd.txt");
    if (sscanf(buf, "size %d %d", &w, &h) == 2)
    {
        RECT rc = {0, 0, w, h};
        AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
        SetWindowPos(hwnd, 0, 0, 0, rc.right - rc.left, rc.bottom - rc.top, SWP_NOMOVE | SWP_NOZORDER);
    }
    else if (!strncmp(buf, "max", 3)) ShowWindow(hwnd, SW_MAXIMIZE);
    else if (!strncmp(buf, "mini", 4)) ShowWindow(hwnd, SW_MINIMIZE);
    else if (!strncmp(buf, "rest", 4)) ShowWindow(hwnd, SW_RESTORE);
    else if (!strncmp(buf, "hide", 4)) ShowWindow(hwnd, SW_HIDE);
    else if (!strncmp(buf, "show", 4)) ShowWindow(hwnd, SW_SHOW);
    else if (!strncmp(buf, "quit", 4)) DestroyWindow(hwnd);
}

static LRESULT CALLBACK wndproc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_TIMER: if (wp == 1) DestroyWindow(w); else if (wp == 2) poll_command(); return 0;
    case WM_SIZE: put_bounds(); return 0;
    case WM_DESTROY: PostQuitMessage(result); return 0;
    case WM_ERASEBKGND:
        if (transparent)
        {
            RECT rc; int x; HBRUSH m = CreateSolidBrush(RGB(255, 0, 255));
            GetClientRect(w, &rc);
            FillRect((HDC)wp, &rc, (HBRUSH)GetStockObject(WHITE_BRUSH));
            for (x = 0; x < rc.right; x += 80) { RECT r = {x, 0, x + 40, rc.bottom}; FillRect((HDC)wp, &r, m); }
            DeleteObject(m);
            return 1;
        }
    }
    return DefWindowProcW(w, msg, wp, lp);
}

int main(int argc, char **argv)
{
    WCHAR userdata[MAX_PATH], browser[MAX_PATH];
    int seconds = argc > 4 ? atoi(argv[4]) : 60, i;
    WNDCLASSW wc = {0};
    HMODULE loader;
    create_env_fn create_env;
    RECT rc = {0, 0, 1200, 800};
    MSG m;
    HRESULT hr;

    if (argc < 4) return 9;
    MultiByteToWideChar(CP_ACP, 0, argv[1], -1, browser, MAX_PATH);
    MultiByteToWideChar(CP_ACP, 0, argv[2], -1, userdata, MAX_PATH);
    MultiByteToWideChar(CP_ACP, 0, argv[3], -1, url, 512);
    for (i = 5; i < argc; i++) if (!strcmp(argv[i], "transparent")) transparent = 1;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    OleInitialize(NULL);
    wc.lpfnWndProc = wndproc; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"dcw";
    wc.hbrBackground = (HBRUSH)GetStockObject(GRAY_BRUSH); wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    RegisterClassW(&wc);
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    hwnd = CreateWindowExW(0, L"dcw", L"dcw", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN, 100, 60,
                           rc.right - rc.left, rc.bottom - rc.top, 0, 0, wc.hInstance, 0);
    for (i = 5; i < argc; i++) if (!strcmp(argv[i], "layered"))
    {
        SetWindowLongW(hwnd, GWL_EXSTYLE, GetWindowLongW(hwnd, GWL_EXSTYLE) | WS_EX_LAYERED);
        SetLayeredWindowAttributes(hwnd, 0, 200, LWA_ALPHA);
    }
    if (!(loader = LoadLibraryW(L"WebView2Loader.dll"))) { printf("no WebView2Loader.dll\n"); return 4; }
    create_env = (create_env_fn)GetProcAddress(loader, "CreateCoreWebView2EnvironmentWithOptions");
    hr = create_env(browser[0] == '-' ? NULL : browser, userdata, &options, &env_handler);
    printf("CreateCoreWebView2EnvironmentWithOptions: hr=%08lx\n", hr); fflush(stdout);
    if (FAILED(hr)) return 5;
    SetTimer(hwnd, 1, seconds * 1000, NULL);
    SetTimer(hwnd, 2, 100, NULL);
    while (GetMessageW(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessageW(&m); }
    if (controller) ((HRESULT (WINAPI *)(void *))VT(controller)[24])(controller); /* Close */
    printf("exit result=%d\n", result);
    return result;
}
