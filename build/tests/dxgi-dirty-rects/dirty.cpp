/* dirty.cpp -- Present1 with dirty rects and a scroll rect on multi-buffer sequential swap chains.
 *
 * DXGI completes the back buffer from the previous frame when it is presented ("Flip model, dirty rectangles, scrolled
 * areas"), so every presented frame is whole. The program draws only the dirty rects, as Chromium's software output
 * does, keeps its own model of the frame, and after every Present compares two things with it, pixel by pixel:
 *   buffer  the presented buffer (GetBuffer(BufferCount - 1) after the flip)
 *   window  what the window shows (composition chains; read back with GetDC on our window)
 * Also: DXGI_PRESENT_TEST shows nothing, ResizeBuffers starts over, presents while minimized do not lose areas.
 * usage: dirty [name]        exit code = number of failed cases
 *        dirty bench         time per frame, 1920x1080, whole frames and one small dirty rect (sync interval 0)
 * build: x86_64-w64-mingw32-g++ -O1 -static -o dirty.exe dirty.cpp -ld3d11 -ldxgi -lole32 -lgdi32 -luser32 -luuid */
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <dcomp.h>
#include <stdio.h>
#include <string.h>
#include <vector>

typedef std::vector<DWORD> Frame;
static ID3D11Device *dev; static ID3D11DeviceContext *ctx; static IDXGIFactory2 *factory;
static int failures;
static const char *only;

static void pump(DWORD ms)
{
    DWORD end = GetTickCount() + ms; MSG m;
    do { while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&m); Sleep(5); } while ((int)(end - GetTickCount()) > 0);
}

struct Chain
{
    HWND hwnd = 0; IDXGISwapChain1 *sc = 0; IDCompositionDevice *dc = 0; IDCompositionTarget *target = 0; IDCompositionVisual *visual = 0;
    int w = 0, h = 0, bufs = 0; bool comp = false, bad = false; Frame model; const char *name; int step = 0;

    bool open(const char *n, bool composition, DXGI_SWAP_EFFECT effect, int buffers)
    {
        DXGI_SWAP_CHAIN_DESC1 d = {}; HRESULT hr; RECT r = {0, 0, 400, 300};
        if (only && strcmp(only, n)) return false;
        name = n; comp = composition; bufs = buffers; w = 400; h = 300;
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        hwnd = CreateWindowW(L"dirty", L"dirty", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, r.right - r.left, r.bottom - r.top, 0, 0, 0, 0);
        pump(300);
        d.Width = w; d.Height = h; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferCount = buffers;
        d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.SwapEffect = effect; d.Scaling = DXGI_SCALING_STRETCH;
        if (comp)
        {
            HRESULT (WINAPI *create)(IDXGIDevice *, REFIID, void **) =
                (HRESULT (WINAPI *)(IDXGIDevice *, REFIID, void **))GetProcAddress(LoadLibraryA("dcomp.dll"), "DCompositionCreateDevice");
            IDXGIDevice *xd = 0; dev->QueryInterface(__uuidof(IDXGIDevice), (void **)&xd);
            d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
            hr = factory->CreateSwapChainForComposition(dev, &d, 0, &sc);
            if (SUCCEEDED(hr)) hr = create(xd, __uuidof(IDCompositionDevice), (void **)&dc);
            if (SUCCEEDED(hr)) hr = dc->CreateTargetForHwnd(hwnd, TRUE, &target);
            if (SUCCEEDED(hr)) hr = dc->CreateVisual(&visual);
            if (SUCCEEDED(hr)) hr = visual->SetContent(sc);
            if (SUCCEEDED(hr)) hr = target->SetRoot(visual);
            if (SUCCEEDED(hr)) hr = dc->Commit();
            xd->Release();
        }
        else hr = factory->CreateSwapChainForHwnd(dev, hwnd, &d, 0, 0, &sc);
        if (FAILED(hr)) { printf("SKIP %-14s swap chain: hr=%08lx\n", n, hr); return false; }
        model.assign(w * h, 0);
        return true;
    }
    /* draw into the model and into the back buffer */
    void fill(RECT r, DWORD color, bool in_model = true)
    {
        ID3D11Texture2D *bb = 0; int pw = r.right - r.left, ph = r.bottom - r.top; Frame px(pw * ph);
        for (int y = 0; y < ph; y++) for (int x = 0; x < pw; x++) /* a pattern, so that moved content is seen */
        {
            DWORD c = 0xff000000 | (color ^ ((x + r.left) * 3 % 64) ^ (((y + r.top) * 5 % 64) << 8));
            px[y * pw + x] = c; if (in_model) model[(y + r.top) * w + x + r.left] = c;
        }
        D3D11_BOX box = {(UINT)r.left, (UINT)r.top, 0, (UINT)r.right, (UINT)r.bottom, 1};
        sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&bb);
        ctx->UpdateSubresource(bb, 0, &box, px.data(), pw * 4, 0); bb->Release();
    }
    void present(std::vector<RECT> dirty, RECT *scroll = 0, POINT *off = 0)
    {
        DXGI_PRESENT_PARAMETERS p = {(UINT)dirty.size(), dirty.empty() ? 0 : dirty.data(), scroll, off};
        HRESULT hr = sc->Present1(0, 0, &p);
        if (FAILED(hr)) { printf("     %s step %d: Present1 hr=%08lx\n", name, step, hr); bad = true; }
    }
    void part(RECT r, DWORD color) { fill(r, color); present({r}); }
    void compare(const char *what, const Frame &f)
    {
        int n = 0, x0 = w, y0 = h, x1 = 0, y1 = 0, black = 0;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
        {
            DWORD a = f[y * w + x] & 0xffffff, b = model[y * w + x] & 0xffffff;
            if (a == b) continue;
            n++; black += !a; if (x < x0) x0 = x; if (y < y0) y0 = y; if (x > x1) x1 = x; if (y > y1) y1 = y;
        }
        if (n) { printf("     %s step %d %s: %d of %d pixels wrong (%d black), in %d,%d-%d,%d\n", name, step, what, n, w * h, black, x0, y0, x1, y1); bad = true; }
    }
    void check(bool window = true)
    {
        ID3D11Texture2D *bb = 0, *st = 0; D3D11_TEXTURE2D_DESC d; D3D11_MAPPED_SUBRESOURCE m; Frame f(w * h);
        step++;
        if (SUCCEEDED(sc->GetBuffer(bufs - 1, __uuidof(ID3D11Texture2D), (void **)&bb)))
        {
            bb->GetDesc(&d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.MiscFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            dev->CreateTexture2D(&d, 0, &st); ctx->CopyResource(st, bb);
            if (SUCCEEDED(ctx->Map(st, 0, D3D11_MAP_READ, 0, &m)))
            {
                for (int y = 0; y < h; y++) memcpy(&f[y * w], (char *)m.pData + y * m.RowPitch, w * 4);
                ctx->Unmap(st, 0); compare("buffer", f);
            }
            st->Release(); bb->Release();
        }
        if (comp && window)
        {
            BITMAPINFO bi = {}; void *bits; HDC dc_ = GetDC(hwnd), mem = CreateCompatibleDC(dc_);
            bi.bmiHeader = {sizeof(bi.bmiHeader), w, -h, 1, 32, BI_RGB};
            HBITMAP bmp = CreateDIBSection(mem, &bi, 0, &bits, 0, 0); HGDIOBJ old = SelectObject(mem, bmp);
            pump(250); BitBlt(mem, 0, 0, w, h, dc_, 0, 0, SRCCOPY); GdiFlush(); memcpy(f.data(), bits, w * h * 4);
            SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem); ReleaseDC(hwnd, dc_); compare("window", f);
        }
    }
    void close()
    {
        printf("%s %s\n", bad ? "FAIL" : "ok  ", name); fflush(stdout); failures += bad;
        if (target) target->SetRoot(0); if (dc) dc->Commit();
        if (visual) visual->Release(); if (target) target->Release(); if (dc) dc->Release();
        sc->Release(); DestroyWindow(hwnd); pump(50);
    }
};

static const RECT A = {20, 20, 120, 80}, B = {200, 150, 320, 260}, C = {80, 50, 260, 200}, D = {0, 0, 400, 30}, ALL = {0, 0, 400, 300};

static void partial(const char *name, bool comp, DXGI_SWAP_EFFECT e, int bufs)
{
    Chain c; if (!c.open(name, comp, e, bufs)) return;
    c.fill(ALL, 0xc04040); c.present({}); c.check();
    c.part(A, 0x40c040); c.check(); c.part(B, 0x4040c0); c.check(); c.part(C, 0xc0c040); c.check(); /* C overlaps both */
    c.part(D, 0x40c0c0); c.check(); c.part(D, 0xc040c0); c.check();
    c.fill(A, 0x808080); c.fill(B, 0x909090); c.present({A, B}); c.check();
    c.part(ALL, 0x305070); c.check(); c.part(A, 0xa0a020); c.check(); /* a dirty rect of the whole frame, as Chromium sends */
    c.close();
}

/* us per frame (draw + Present1 + every frame finished on the GPU at the end) */
static void bench(const char *name, bool comp, bool whole)
{
    Chain c; LARGE_INTEGER f, a, b; const int n = 400; ID3D11Query *q = 0; D3D11_QUERY_DESC qd = {D3D11_QUERY_EVENT, 0}; BOOL done;
    DXGI_SWAP_CHAIN_DESC1 d; RECT r = {30, 30, 94, 94};
    if (!c.open("bench", comp, DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 2)) return;
    c.sc->ResizeBuffers(0, 1920, 1080, DXGI_FORMAT_UNKNOWN, 0); c.sc->GetDesc1(&d); c.w = d.Width; c.h = d.Height;
    dev->CreateQuery(&qd, &q); QueryPerformanceFrequency(&f);
    for (int i = -20; i < n; i++)
    {
        ID3D11Texture2D *bb = 0; ID3D11RenderTargetView *v = 0; float col[4] = {i % 7 / 7.f, .5f, .2f, 1}; static DWORD px[64 * 64];
        if (!i) { ctx->End(q); while (ctx->GetData(q, &done, sizeof(done), 0) != S_OK) Sleep(0); QueryPerformanceCounter(&a); }
        c.sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&bb);
        if (whole || i < -10) { dev->CreateRenderTargetView(bb, 0, &v); ctx->ClearRenderTargetView(v, col); v->Release(); }
        else { D3D11_BOX box = {30, 30, 0, 94, 94, 1}; ctx->UpdateSubresource(bb, 0, &box, px, 256, 0); }
        bb->Release();
        if (whole || i < -10) c.present({}); else c.present({r});
    }
    ctx->End(q); while (ctx->GetData(q, &done, sizeof(done), 0) != S_OK) Sleep(0);
    QueryPerformanceCounter(&b); printf("%-28s %7.1f us per frame\n", name, (b.QuadPart - a.QuadPart) * 1e6 / f.QuadPart / n); fflush(stdout);
    q->Release(); failures = 0; c.sc->Release(); DestroyWindow(c.hwnd); pump(100);
}

int main(int argc, char **argv)
{
    WNDCLASSW wc = {}; IDXGIDevice *xd = 0; IDXGIAdapter *ad = 0;
    only = argc > 1 ? argv[1] : 0;
    wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"dirty"; RegisterClassW(&wc);
    if (FAILED(D3D11CreateDevice(0, D3D_DRIVER_TYPE_HARDWARE, 0, D3D11_CREATE_DEVICE_BGRA_SUPPORT, 0, 0, D3D11_SDK_VERSION, &dev, 0, &ctx)))
    { printf("no D3D11 device\n"); return 99; }
    dev->QueryInterface(__uuidof(IDXGIDevice), (void **)&xd); xd->GetAdapter(&ad); ad->GetParent(__uuidof(IDXGIFactory2), (void **)&factory);

    if (only && !strcmp(only, "bench"))
    {
        for (int i = 0; i < 3; i++)
        { bench("composition, whole frames", true, true); bench("composition, 64x64 rect", true, false); bench("window, whole frames", false, true); bench("window, 64x64 rect", false, false); }
        return 0;
    }
    partial("comp-2", true, DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 2);
    partial("comp-3", true, DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 3);
    partial("hwnd-2", false, DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 2);
    partial("hwnd-3", false, DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 3);
    partial("bitblt-2", false, DXGI_SWAP_EFFECT_SEQUENTIAL, 2);
    {
        Chain c; if (c.open("full-frames", true, DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 2))
        { for (int i = 0; i < 4; i++) { c.fill(ALL, 0x203040 * (i + 1)); c.present({}); c.check(); } c.close(); }
    }
    for (int bufs = 2; bufs <= 3; bufs++)
    {
        /* the example of DXGI_PRESENT_PARAMETERS: the page moves up, a new line and a "video" are drawn */
        Chain c; if (!c.open(bufs == 2 ? "scroll-2" : "scroll-3", true, DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, bufs)) continue;
        c.fill(ALL, 0x6080a0); c.present({}); c.part(A, 0x20c020); c.check();
        for (int i = 0; i < 4; i++)
        {
            RECT video = {50, 60, 150, 120}, line = {0, 280, 400, 300}, scroll = {0, 0, 400, 280}; POINT off = {0, -20};
            memmove(&c.model[0], &c.model[20 * c.w], 280 * c.w * 4);
            c.fill(line, 0x101010 * (i + 5)); c.fill(video, 0x702010 * (i + 1)); c.present({video, line}, &scroll, &off); c.check();
        }
        { /* sideways and down, with a scroll rect inside the frame */
            RECT scroll = {110, 90, 300, 200}, d = {0, 0, 10, 10}; POINT off = {30, 15}; Frame o = c.model;
            for (int y = 90; y < 200; y++) for (int x = 110; x < 300; x++) c.model[y * c.w + x] = o[(y - 15) * c.w + x - 30];
            c.fill(d, 0xffffff); c.present({d}, &scroll, &off); c.check();
        }
        c.part(B, 0x33aa55); c.check(); c.part(D, 0x99aa55); c.check();
        c.close();
    }
    {
        Chain c; if (c.open("present-test", true, DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 2))
        { /* a test present shows nothing: the half-drawn back buffer must not reach the window */
            c.fill(ALL, 0x4060c0); c.present({}); c.check();
            c.fill(C, 0xff00ff, false); c.sc->Present(0, DXGI_PRESENT_TEST); c.check();
            c.fill(C, 0x20a0a0); c.present({C}); c.check(); c.part(A, 0xa0a0a0); c.check(); c.close();
        }
    }
    {
        Chain c; if (c.open("resize", true, DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 2))
        {
            c.fill(ALL, 0x4060c0); c.present({}); c.part(A, 0xa0a0a0); c.check();
            RECT r = {0, 0, 500, 350}; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE); ctx->ClearState(); ctx->Flush();
            SetWindowPos(c.hwnd, 0, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER); pump(200);
            if (FAILED(c.sc->ResizeBuffers(0, 500, 350, DXGI_FORMAT_UNKNOWN, 0))) c.bad = true;
            c.w = 500; c.h = 350; c.model.assign(500 * 350, 0); RECT all = {0, 0, 500, 350};
            c.fill(all, 0x208040); c.present({all}); c.check(); c.part(A, 0xc0a020); c.check(); c.part(B, 0x20a0c0); c.check(); c.close();
        }
    }
    {
        Chain c; if (c.open("minimized", false, DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 2))
        {
            c.fill(ALL, 0x4060c0); c.present({}); c.part(A, 0xa0a0a0); c.check();
            ShowWindow(c.hwnd, SW_MINIMIZE); pump(500);
            /* what is drawn while minimized is part of the frame; it is looked at after the window is back */
            c.part(B, 0x30c030); c.part(D, 0x3030c0); c.part(A, 0xc0c0c0);
            ShowWindow(c.hwnd, SW_RESTORE); pump(500);
            RECT dot = {390, 290, 400, 300}, dot2 = {380, 290, 390, 300};
            c.part(dot, 0xffffff); c.check(); c.part(dot2, 0xffffff); c.check(); c.part(dot, 0x808080); c.check(); c.close();
        }
    }
    printf("%d failed\n", failures);
    return failures;
}
