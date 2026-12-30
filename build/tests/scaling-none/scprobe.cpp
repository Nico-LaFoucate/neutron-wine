// scprobe.exe 12|11 0|1|2 [grab]  -- swap chain scaling probe. 0 = STRETCH, 1 = NONE, 2 = ASPECT_RATIO_STRETCH.
// A child window holds the swap chain. A frame is green with a red bar (40 px) at its bottom and a blue bar (40 px) at its right.
// The parent is magenta. Background color set by the program: orange, later cyan. "grab" = read the screen and print it (Windows).
#define COBJMACROS_NOT
#define INITGUID
#include <windows.h>
#include <d3d12.h>
#include <d3d11_1.h>
#include <dxgi1_6.h>
#include <stdio.h>
#include <string.h>
static HWND top, kid; static IDXGIFactory2 *fac; static IDXGISwapChain1 *sc; static int api, grab; static UINT W, H, bbi;
static ID3D12Device *d12; static ID3D12CommandQueue *q; static ID3D12CommandAllocator *ca; static ID3D12GraphicsCommandList *cl; static ID3D12DescriptorHeap *hp; static ID3D12Fence *fe; static UINT64 fv; static HANDLE ev;
static ID3D11Device *d11; static ID3D11DeviceContext *cx; static ID3D11DeviceContext1 *cx1;
#define CK(x) do { HRESULT hr_ = (x); if (FAILED(hr_)) { printf("FAIL %s 0x%08lx line %d\n", #x, (unsigned long)hr_, __LINE__); fflush(stdout); ExitProcess(3); } } while (0)
static const float GRN[4] = {0,0.6f,0,1}, RED[4] = {0.8f,0,0,1}, BLU[4] = {0,0,0.8f,1};
static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_PAINT && h == top) { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); HBRUSH b = CreateSolidBrush(RGB(200,0,200)); RECT r; GetClientRect(h, &r); FillRect(dc, &r, b); DeleteObject(b); EndPaint(h, &ps); return 0; }
    if (m == WM_ERASEBKGND) return 1;
    return DefWindowProcA(h, m, w, l);
}
static void pump(int ms) { DWORD e = GetTickCount() + ms; MSG m; do { while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); } Sleep(10); } while ((int)(e - GetTickCount()) > 0); }
static void idle(void) { if (api != 12) return; CK(q->Signal(fe, ++fv)); if (fe->GetCompletedValue() < fv) { CK(fe->SetEventOnCompletion(fv, ev)); WaitForSingleObject(ev, 5000); } }
static void draw(void)
{
    RECT rr = {0,(LONG)H-40,(LONG)W,(LONG)H}, rb = {(LONG)W-40,0,(LONG)W,(LONG)H};
    if (api == 12) {
        IDXGISwapChain3 *s3; CK(sc->QueryInterface(__uuidof(IDXGISwapChain3), (void**)&s3)); bbi = s3->GetCurrentBackBufferIndex(); s3->Release();
        ID3D12Resource *b; CK(sc->GetBuffer(bbi, __uuidof(ID3D12Resource), (void**)&b)); D3D12_CPU_DESCRIPTOR_HANDLE h;
        h = hp->GetCPUDescriptorHandleForHeapStart(); d12->CreateRenderTargetView(b, NULL, h);
        CK(ca->Reset()); CK(cl->Reset(ca, NULL)); D3D12_RESOURCE_BARRIER t; memset(&t, 0, sizeof t); t.Transition.pResource = b; t.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        t.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT; t.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET; cl->ResourceBarrier(1, &t);
        cl->ClearRenderTargetView(h, GRN, 0, NULL); cl->ClearRenderTargetView(h, BLU, 1, &rb); cl->ClearRenderTargetView(h, RED, 1, &rr);
        t.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET; t.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT; cl->ResourceBarrier(1, &t);
        CK(cl->Close()); ID3D12CommandList *l = cl; q->ExecuteCommandLists(1, &l); idle(); b->Release();
    } else {
        ID3D11Texture2D *b; ID3D11RenderTargetView *v; CK(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&b)); CK(d11->CreateRenderTargetView(b, NULL, &v));
        cx->ClearRenderTargetView(v, GRN); cx1->ClearView(v, BLU, &rb, 1); cx1->ClearView(v, RED, &rr, 1); v->Release(); b->Release();
    }
}
static void present(void) { draw(); CK(sc->Present(1, 0)); idle(); pump(60); }
static void bsize(UINT w, UINT h) { idle(); if (cx) { cx->ClearState(); cx->Flush(); } CK(sc->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0)); W = w; H = h; }
static void wsize(int w, int h) { SetWindowPos(kid, 0, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); }
static void bg(float r, float g, float b) { DXGI_RGBA c = {r,g,b,1}; CK(sc->SetBackgroundColor(&c)); }
static void line(HDC dc, int x, int y, int dx, int dy, int n, const char *t)
{
    COLORREF p = 0; int s = 0; printf("   %s:", t);
    for (int i = 0; i <= n; i++) { COLORREF c = i < n ? GetPixel(dc, x + dx*i, y + dy*i) : ~0u; if (!i) p = c; if (c != p) { printf(" %d-%d=%02x%02x%02x", s, i-1, GetRValue(p), GetGValue(p), GetBValue(p)); s = i; p = c; } } printf("\n");
}
static void hold(const char *n, const char *want)
{
    RECT r; pump(500); GetClientRect(kid, &r); printf("HOLD %s window %ldx%ld buffer %ux%u | %s\n", n, r.right, r.bottom, W, H, want);
    if (grab) { POINT o = {0,0}; ClientToScreen(kid, &o); HDC s = GetDC(0), m = CreateCompatibleDC(s); HBITMAP b = CreateCompatibleBitmap(s, 760, 560); SelectObject(m, b); BitBlt(m, 0, 0, 760, 560, s, o.x, o.y, SRCCOPY);
        line(m, 100, 0, 0, 1, 560, "down at x=100  "); line(m, 0, 100, 1, 0, 760, "across at y=100"); DeleteDC(m); DeleteObject(b); ReleaseDC(0, s); }
    fflush(stdout); pump(grab ? 300 : 2600);
}
int main(int c, char **v)
{
    api = c > 1 ? atoi(v[1]) : 12; int sca = c > 2 ? atoi(v[2]) : 1; grab = c > 3 && !strcmp(v[3], "grab");
    bool unaware = c > 3 && !strcmp(v[3], "unaware"), clip = c > 3 && !strcmp(v[3], "clip"); if (!unaware) SetProcessDPIAware(); WNDCLASSA wc = {}; wc.lpfnWndProc = wp; wc.hInstance = GetModuleHandleA(0); wc.lpszClassName = "scprobe"; wc.hCursor = LoadCursorA(0, (LPCSTR)IDC_ARROW); RegisterClassA(&wc);
    top = CreateWindowA("scprobe", "scprobe", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_VISIBLE, 60, 60, clip ? 500 : 900, clip ? 350 : 700, 0, 0, wc.hInstance, 0);
    kid = CreateWindowA("scprobe", "", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 40, 30, 600, 400, top, 0, wc.hInstance, 0); SetForegroundWindow(top); pump(400);
    CK(CreateDXGIFactory1(__uuidof(IDXGIFactory2), (void**)&fac)); IUnknown *dev;
    if (api == 12) {
        CK(D3D12CreateDevice(NULL, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), (void**)&d12)); D3D12_COMMAND_QUEUE_DESC qd = {}; CK(d12->CreateCommandQueue(&qd, __uuidof(ID3D12CommandQueue), (void**)&q));
        CK(d12->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), (void**)&ca)); CK(d12->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, ca, NULL, __uuidof(ID3D12GraphicsCommandList), (void**)&cl)); cl->Close();
        D3D12_DESCRIPTOR_HEAP_DESC hd = {}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 1; CK(d12->CreateDescriptorHeap(&hd, __uuidof(ID3D12DescriptorHeap), (void**)&hp)); CK(d12->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), (void**)&fe)); ev = CreateEventA(0,0,0,0); dev = q;
    } else { CK(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, 0, 0, NULL, 0, D3D11_SDK_VERSION, &d11, NULL, &cx)); CK(cx->QueryInterface(__uuidof(ID3D11DeviceContext1), (void**)&cx1)); dev = d11; }
    DXGI_SWAP_CHAIN_DESC1 sd = {}; W = sd.Width = 600; H = sd.Height = 400; sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM; sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 3; sd.Scaling = (DXGI_SCALING)sca; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    CK(fac->CreateSwapChainForHwnd(dev, kid, &sd, NULL, NULL, &sc)); fac->MakeWindowAssociation(kid, DXGI_MWA_NO_ALT_ENTER);
    printf("probe api %d scaling %d\n", api, sca);
    present(); present(); hold("same", "plain frame, same size as the window");
    bsize(400, 300); present(); hold("defcolor", "small buffer, no color ever set (what is the default?)");
    bg(1.f, 0.5f, 0); hold("setonly", "orange set, not presented: must look like the hold before");
    present(); hold("small", "NONE: orange outside the 400x300 frame");
    bsize(600, 400); present(); present(); wsize(500, 300); hold("shrink", "window made smaller, no new frame. NONE: 1:1, no red, no blue");
    wsize(700, 500); hold("grow", "window made larger, no new frame. NONE: 1:1 + orange");
    wsize(600, 400); bsize(600, 400); present(); present(); bsize(600, 300); present(); wsize(600, 300); hold("aeorder", "buffer 300 high presented, then the window follows. NONE: exact frame, red bar 40 px");
    wsize(600, 400); present(); bg(0, 1.f, 1.f); present(); hold("color2", "NONE: cyan below the frame");
    printf("DONE\n"); fflush(stdout); return 0;
}
