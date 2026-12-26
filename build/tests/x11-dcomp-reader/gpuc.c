/* gpuc.c -- a window with a GPU child window that presents ONE frame (green/magenta) and then nothing; steps, each 1.5 s, step name in C:\dc\step.txt */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <d3d11.h>
#include <stdio.h>
static HWND top, kid, cov; static IDXGISwapChain *sc; static ID3D11Device *dev; static ID3D11DeviceContext *ctx;
static void frame(float r, float g, float b) { ID3D11Texture2D *t; ID3D11RenderTargetView *v; float c[4] = {r, g, b, 1}; IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&t); ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)t, NULL, &v); ID3D11DeviceContext_ClearRenderTargetView(ctx, v, c); IDXGISwapChain_Present(sc, 1, 0); ID3D11RenderTargetView_Release(v); ID3D11Texture2D_Release(t); }
static LRESULT CALLBACK wp(HWND w, UINT m, WPARAM a, LPARAM l) { if (m == WM_ERASEBKGND && w == kid) return 1; return DefWindowProcW(w, m, a, l); }
static void pump(DWORD ms) { DWORD t = GetTickCount(); MSG m; while (GetTickCount() - t < ms) { while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&m); Sleep(5); } }
static void step(const char *s) { FILE *f; pump(700); f = fopen("C:\\dc\\step.tmp", "w"); fputs(s, f); fclose(f); MoveFileExA("C:\\dc\\step.tmp", "C:\\dc\\step.txt", MOVEFILE_REPLACE_EXISTING); pump(1800); }
int main(void)
{
    WNDCLASSW wc = {0}; DXGI_SWAP_CHAIN_DESC d = {0}; HRESULT hr;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); wc.lpfnWndProc = wp; wc.lpszClassName = L"gpuc"; wc.hbrBackground = CreateSolidBrush(RGB(0, 192, 255)); RegisterClassW(&wc);
    wc.lpszClassName = L"cov"; wc.hbrBackground = CreateSolidBrush(RGB(255, 128, 0)); RegisterClassW(&wc);
    top = CreateWindowExW(0, L"gpuc", L"gpuc", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_VISIBLE, 100, 60, 900, 700, 0, 0, 0, 0); kid = CreateWindowExW(0, L"gpuc", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 100, 100, 600, 400, top, 0, 0, 0); pump(1000);
    d.BufferCount = 2; d.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.OutputWindow = kid; d.SampleDesc.Count = 1; d.Windowed = TRUE; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    hr = D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &d, &sc, &dev, NULL, &ctx); printf("hr %08lx\n", hr); fflush(stdout); if (FAILED(hr)) return 1;
    frame(0, .8f, 0); step("first");
    cov = CreateWindowExW(0, L"cov", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 200, 200, 300, 150, top, 0, 0, 0); SetWindowPos(cov, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); step("covered"); DestroyWindow(cov); step("uncovered");
    cov = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"cov", L"", WS_POPUP | WS_VISIBLE, 300, 300, 300, 150, top, 0, 0, 0); step("popup"); DestroyWindow(cov); step("popup-gone");
    ShowWindow(top, SW_MINIMIZE); pump(1200); ShowWindow(top, SW_RESTORE); step("restored");
    SetWindowPos(top, 0, 0, 0, 1000, 760, SWP_NOMOVE | SWP_NOZORDER); step("parent-resized");
    SetWindowPos(kid, 0, 160, 140, 0, 0, SWP_NOSIZE | SWP_NOZORDER); step("child-moved");
    ShowWindow(kid, SW_HIDE); pump(500); ShowWindow(kid, SW_SHOW); step("child-hidden-shown");
    InvalidateRect(top, NULL, TRUE); step("parent-repaint");
    frame(1, 0, 1); step("second-frame"); step("end"); return 0;
}
