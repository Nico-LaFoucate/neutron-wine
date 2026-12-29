/* cepx.c -- the way a CEP panel is drawn, without Adobe: the program owns the panel host window (class of a PlugPlug panel), a second process owns the
 * browser windows inside it and presents a composition swap chain bound with DirectComposition to its innermost window.
 * cepx.exe [clip]           program; steps as gpuc.c writes them (C:\dc\step.txt), commands to the panel by window message
 * cepx.exe cpu SECONDS [anim [x|d]]  only show it; with x leave by ExitProcess while frames arrive, with d destroy the window first
 * cepx.exe panel HWND       second process */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <stdio.h>
#define CMD (WM_APP + 1)
static IDXGISwapChain1 *sc; static ID3D11Device *dev; static ID3D11DeviceContext *ctx; static HWND inner; static int cw, ch, anim, nframe;
static HWND top, host, cov;
/* green left half, magenta right half, a white bar whose place shows the frame number */
static void frame(void)
{
    ID3D11Texture2D *t, *s; D3D11_TEXTURE2D_DESC d; D3D11_SUBRESOURCE_DATA i; DWORD *p = malloc(cw * ch * 4); int x, y, b = (nframe++ * 8) % (cw - 40);
    for (y = 0; y < ch; y++) for (x = 0; x < cw; x++) p[y * cw + x] = y < 20 ? (x >= b && x < b + 40 ? 0xffffffff : 0xff202020) : x < cw / 2 ? 0xff00cc00 : 0xffff00ff;
    IDXGISwapChain1_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&t); ID3D11Texture2D_GetDesc(t, &d); d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.MiscFlags = 0; i.pSysMem = p; i.SysMemPitch = cw * 4;
    ID3D11Device_CreateTexture2D(dev, &d, &i, &s); ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)t, (ID3D11Resource *)s); ID3D11Texture2D_Release(s); ID3D11Texture2D_Release(t); free(p);
    IDXGISwapChain1_Present(sc, 1, 0);
}
static LRESULT CALLBACK bwp(HWND w, UINT m, WPARAM a, LPARAM l)
{
    if (m == WM_ERASEBKGND) return 1;
    if (m == CMD && a == 1) { frame(); return 0; }
    if (m == CMD && a == 2) { anim = l; return 0; }
    return DefWindowProcW(w, m, a, l);
}
static int panel(HWND parent)
{
    WNDCLASSW wc = {0}; RECT r; HWND a, b; HRESULT hr; IDXGIDevice *gd; IDXGIAdapter *ad; IDXGIFactory2 *fa; IDCompositionDevice *dc; IDCompositionTarget *tg; IDCompositionVisual *v; DXGI_SWAP_CHAIN_DESC1 d = {0}; MSG m;
    wc.lpfnWndProc = bwp; wc.lpszClassName = L"CefBrowserWindow"; RegisterClassW(&wc); wc.lpszClassName = L"Chrome_WidgetWin_0"; RegisterClassW(&wc); wc.lpszClassName = L"Intermediate D3D Window"; RegisterClassW(&wc);
    GetClientRect(parent, &r); cw = r.right; ch = r.bottom;
    a = CreateWindowExW(0, L"CefBrowserWindow", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, cw, ch, parent, 0, 0, 0);
    b = CreateWindowExW(0, L"Chrome_WidgetWin_0", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, cw, ch, a, 0, 0, 0);
    inner = CreateWindowExW(0, L"Intermediate D3D Window", L"", WS_CHILD | WS_VISIBLE | WS_DISABLED | WS_CLIPSIBLINGS, 0, 0, cw, ch, b, 0, 0, 0);
    hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, NULL, &ctx); printf("device %08lx %dx%d\n", hr, cw, ch); if (FAILED(hr)) return 1;
    ID3D11Device_QueryInterface(dev, &IID_IDXGIDevice, (void **)&gd); IDXGIDevice_GetAdapter(gd, &ad); IDXGIAdapter_GetParent(ad, &IID_IDXGIFactory2, (void **)&fa);
    d.Width = cw; d.Height = ch; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    hr = IDXGIFactory2_CreateSwapChainForComposition(fa, (IUnknown *)dev, &d, NULL, &sc); printf("chain %08lx\n", hr); if (FAILED(hr)) return 2;
    frame();
    hr = DCompositionCreateDevice(gd, &IID_IDCompositionDevice, (void **)&dc); printf("dcomp %08lx\n", hr); if (FAILED(hr)) return 3;
    hr = IDCompositionDevice_CreateTargetForHwnd(dc, inner, TRUE, &tg); printf("target %08lx\n", hr); IDCompositionDevice_CreateVisual(dc, &v); IDCompositionVisual_SetContent(v, (IUnknown *)sc); IDCompositionTarget_SetRoot(tg, v); IDCompositionDevice_Commit(dc); frame(); fflush(stdout);
    SetPropW(parent, L"panel", inner);
    while (IsWindow(parent)) { while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&m); if (anim) frame(); else Sleep(10); }
    return 0;
}
static LRESULT CALLBACK wp(HWND w, UINT m, WPARAM a, LPARAM l) { return DefWindowProcW(w, m, a, l); }
static void pump(DWORD ms) { DWORD t = GetTickCount(); MSG m; while (GetTickCount() - t < ms) { while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&m); Sleep(5); } }
static void step(const char *s) { FILE *f; pump(900); f = fopen("C:\\dc\\step.tmp", "w"); fputs(s, f); fclose(f); MoveFileExA("C:\\dc\\step.tmp", "C:\\dc\\step.txt", MOVEFILE_REPLACE_EXISTING); pump(1800); }
int main(int argc, char **argv)
{
    WNDCLASSW wc = {0}; char cmd[300], self[MAX_PATH]; STARTUPINFOA si = {sizeof(si)}; PROCESS_INFORMATION pi; int i, clip = argc > 1 && !strcmp(argv[1], "clip"), secs;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (argc > 2 && !strcmp(argv[1], "panel")) return panel((HWND)(ULONG_PTR)strtoul(argv[2], NULL, 16));
    wc.lpfnWndProc = wp; wc.lpszClassName = L"cepx"; wc.hbrBackground = CreateSolidBrush(RGB(0, 192, 255)); RegisterClassW(&wc); wc.lpszClassName = L"WC_PLUGPLUG_HTMLEXTENSION_CLASS_NAME"; wc.hbrBackground = GetStockObject(WHITE_BRUSH); RegisterClassW(&wc);
    wc.lpszClassName = L"cov"; wc.hbrBackground = CreateSolidBrush(RGB(255, 128, 0)); RegisterClassW(&wc);
    top = CreateWindowExW(0, L"cepx", L"cepx", WS_OVERLAPPEDWINDOW | WS_VISIBLE | (clip ? WS_CLIPCHILDREN : 0), 100, 60, 900, 700, 0, 0, 0, 0);
    host = CreateWindowExW(0, L"WC_PLUGPLUG_HTMLEXTENSION_CLASS_NAME", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | (clip ? WS_CLIPCHILDREN : 0), 100, 100, 600, 420, top, 0, 0, 0); pump(500);
    GetModuleFileNameA(NULL, self, MAX_PATH); if (sizeof(void *) == 4) strcpy(self, "C:\\dc\\cepx2.exe"); /* 32-bit program, 64-bit browser process */ sprintf(cmd, "\"%s\" panel %08lx", self, (DWORD)(ULONG_PTR)host); CreateProcessA(NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi);
    for (i = 0; i < 200 && !(inner = GetPropW(host, L"panel")); i++) pump(100); printf("inner %p\n", inner); fflush(stdout);
    if (argc > 2 && !strcmp(argv[1], "cpu")) { secs = atoi(argv[2]); if (argc > 3) PostMessageW(inner, CMD, 2, 1); if (argc > 4) { pump(secs * 1000); if (argv[4][0] == 'x') ExitProcess(7); DestroyWindow(top); return 7; } step("cpu"); pump(secs * 1000); step("end"); DestroyWindow(top); return 0; }
    step("first"); PostMessageW(inner, CMD, 1, 0); step("second");
    cov = CreateWindowExW(0, L"cov", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 200, 200, 300, 150, top, 0, 0, 0); SetWindowPos(cov, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); step("covered"); DestroyWindow(cov); step("uncovered");
    ShowWindow(top, SW_MINIMIZE); pump(1200); ShowWindow(top, SW_RESTORE); step("restored");
    SetWindowPos(top, 0, 0, 0, 1000, 760, SWP_NOMOVE | SWP_NOZORDER); step("parent-resized"); SetWindowPos(host, 0, 160, 140, 0, 0, SWP_NOSIZE | SWP_NOZORDER); step("host-moved");
    ShowWindow(host, SW_HIDE); step("host-hidden"); ShowWindow(host, SW_SHOW); step("host-shown"); InvalidateRect(top, NULL, TRUE); step("parent-repaint"); InvalidateRect(host, NULL, TRUE); step("host-repaint");
    PostMessageW(inner, CMD, 1, 0); step("new-frame"); step("end"); DestroyWindow(top); return 0;
}
