// d2tall.cpp -- an ID2D1HwndRenderTarget taller or wider than one Direct3D texture (16384).
// Good: PASS (before d93: Resize 80070057, EndDraw 88990001; created that large: the program ends with a page fault).
// "more than 16" is more than one of the 16 samples of an edge: ordinary targets near 16000 pixels have that rounding too.
// Draws a scene into a child window larger than its parent, then compares what the window shows with the same
// scene drawn into an ordinary window through a translation. Usage: d2tall W H [default|soft|hw] [resize]; SAVE=1 writes the pictures to C:\t
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define max(a, b) ((a) > (b) ? (a) : (b))
static ID2D1Factory *fac; static IDWriteFactory *dw; static HWND top;
static const int VW = 300, VH = 600;
static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM w, LPARAM l)
{ if (m == WM_PAINT) { ValidateRect(h, 0); return 0; } if (m == WM_ERASEBKGND) return 1; return DefWindowProcW(h, m, w, l); }
static void pump() { MSG m; while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&m); }
struct T { HWND h; ID2D1HwndRenderTarget *rt; HRESULT hr; };
static T mk(int x, int y, int w, int h, D2D1_RENDER_TARGET_TYPE type, bool resize)
{
    T t; t.h = CreateWindowExW(0, L"d2tall", 0, WS_CHILD | WS_VISIBLE, x, y, w, h, top, 0, 0, 0); t.rt = 0;
    D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties(type, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96, 96);
    D2D1_SIZE_U s = D2D1::SizeU(w, h);
    t.hr = fac->CreateHwndRenderTarget(p, D2D1::HwndRenderTargetProperties(t.h, resize ? D2D1::SizeU(64, 64) : s, D2D1_PRESENT_OPTIONS_RETAIN_CONTENTS), &t.rt);
    if (SUCCEEDED(t.hr) && resize) t.hr = t.rt->Resize(s);
    return t;
}
// one cell of the scene, 300 x 100 at (x, y)
static void cell(ID2D1RenderTarget *rt, float x, float y, int n)
{
    ID2D1SolidColorBrush *b; ID2D1Factory *f = fac;
    rt->CreateSolidColorBrush(D2D1::ColorF((n * 37 % 256) / 255.f, (n * 91 % 256) / 255.f, (n * 53 % 256) / 255.f), &b);
    rt->FillRectangle(D2D1::RectF(x + 2, y + 2, x + 60, y + 40), b);
    rt->FillRectangle(D2D1::RectF(x + 2.4f, y + 44.3f, x + 60.7f, y + 60.6f), b);
    rt->DrawRectangle(D2D1::RectF(x + 65.5f, y + 5.5f, x + 100.5f, y + 45.5f), b, 1);
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x + 130, y + 30), 22, 27), b);
    rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(x + 180, y + 30), 20, 25), b, 2.5f);
    rt->DrawLine(D2D1::Point2F(x + 5, y + 98), D2D1::Point2F(x + 295, y + 63), b, 1.7f);
    // rounded layer mask
    ID2D1RoundedRectangleGeometry *g; f->CreateRoundedRectangleGeometry(D2D1::RoundedRect(D2D1::RectF(x + 210, y + 4, x + 290, y + 54), 15, 15), &g);
    ID2D1Layer *l; rt->CreateLayer(&l); rt->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), g), l);
    ID2D1GradientStopCollection *c; D2D1_GRADIENT_STOP st[2] = {{0, D2D1::ColorF(1, 0, 0)}, {1, D2D1::ColorF(0, 0, 1)}};
    rt->CreateGradientStopCollection(st, 2, &c); ID2D1LinearGradientBrush *lg;
    rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(x + 210, y), D2D1::Point2F(x + 290, y + 54)), c, &lg);
    rt->FillRectangle(D2D1::RectF(x + 200, y, x + 300, y + 60), lg); rt->PopLayer(); lg->Release(); c->Release(); l->Release(); g->Release();
    // clipped fill, bitmap, text
    rt->PushAxisAlignedClip(D2D1::RectF(x + 70, y + 50, x + 110, y + 95), D2D1_ANTIALIAS_MODE_ALIASED);
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x + 90, y + 72), 30, 15), b); rt->PopAxisAlignedClip();
    DWORD px[64]; for (int i = 0; i < 64; i++) px[i] = 0xff000000 | (i * 0x030507 + n * 0x111);
    ID2D1Bitmap *bm; rt->CreateBitmap(D2D1::SizeU(8, 8), px, 32, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE)), &bm);
    if (bm) { rt->DrawBitmap(bm, D2D1::RectF(x + 230, y + 62, x + 262, y + 94), 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR); bm->Release(); }
    IDWriteTextFormat *tf; dw->CreateTextFormat(L"Arial", 0, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13, L"en-us", &tf);
    WCHAR s[32]; wsprintfW(s, L"Row %d Ag", n); rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    rt->DrawText(s, lstrlenW(s), tf, D2D1::RectF(x + 120, y + 70, x + 225, y + 95), b); tf->Release(); b->Release();
}
static HRESULT scene(ID2D1RenderTarget *rt, int W, int H, int vx, int vy, int ox, int oy)
{
    rt->BeginDraw(); rt->SetTransform(D2D1::Matrix3x2F::Translation((float)-ox, (float)-oy));
    rt->Clear(D2D1::ColorF(0.1f, 0.12f, 0.14f));
    for (int y = vy / 100 * 100 - 100; y < vy + VH + 100; y += 100) for (int x = vx / 300 * 300 - 300; x < vx + VW + 300; x += 300)
        if (x >= 0 && y >= 0 && x < W && y < H) cell(rt, (float)x, (float)y, y / 100 + x / 300 * 7);
    ID2D1SolidColorBrush *b; rt->CreateSolidColorBrush(D2D1::ColorF(0.2f, 0.5f, 1), &b);
    rt->DrawRectangle(D2D1::RectF(.5f, .5f, W - .5f, H - .5f), b, 1);           // the frame After Effects draws, as large as the target
    rt->DrawLine(D2D1::Point2F(0, 0), D2D1::Point2F((float)W, (float)H), b, 3); // a diagonal through all tiles
    b->Release(); return rt->EndDraw();
}
static DWORD *grab(HWND h, int x, int y)
{
    BITMAPINFO bi = {{sizeof(BITMAPINFOHEADER), VW, -VH, 1, 32}}; DWORD *p; HDC w = GetDC(h), m = CreateCompatibleDC(w);
    HBITMAP bm = CreateDIBSection(w, &bi, 0, (void **)&p, 0, 0); SelectObject(m, bm); BitBlt(m, 0, 0, VW, VH, w, x, y, SRCCOPY); GdiFlush();
    DWORD *r = (DWORD *)malloc(VW * VH * 4); memcpy(r, p, VW * VH * 4); DeleteDC(m); DeleteObject(bm); ReleaseDC(h, w); return r;
}
static void save(const char *n, DWORD *p)
{
    FILE *f = fopen(n, "wb"); if (!f) return; BITMAPFILEHEADER h = {0x4d42, (DWORD)(54 + VW * VH * 4), 0, 0, 54}; BITMAPINFOHEADER i = {40, VW, -VH, 1, 32};
    fwrite(&h, 14, 1, f); fwrite(&i, 40, 1, f); fwrite(p, 4, VW * VH, f); fclose(f);
}
int main(int c, char **v)
{
    int W = atoi(v[1]), H = atoi(v[2]); D2D1_RENDER_TARGET_TYPE ty = D2D1_RENDER_TARGET_TYPE_DEFAULT; bool rs = false; int bad = 0;
    for (int i = 3; i < c; i++) { if (!strcmp(v[i], "hw")) ty = D2D1_RENDER_TARGET_TYPE_HARDWARE; if (!strcmp(v[i], "soft")) ty = D2D1_RENDER_TARGET_TYPE_SOFTWARE; if (!strcmp(v[i], "resize")) rs = true; }
    WNDCLASSW wc = {0, wp, 0, 0, 0, 0, 0, 0, 0, L"d2tall"}; RegisterClassW(&wc);
    top = CreateWindowExW(0, L"d2tall", L"d2tall", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN, 60, 60, 660, 660, 0, 0, 0, 0);
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &fac); DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown **)&dw);
    HWND clip = CreateWindowExW(0, L"d2tall", 0, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, VW, VH, top, 0, 0, 0);
    T big = mk(0, 0, W, H, ty, rs), ref = mk(VW + 10, 0, VW, VH, ty, false); SetParent(big.h, clip); pump();
    printf("%dx%d type %d %s: hr %08lx", W, H, ty, rs ? "Resize" : "create", (long)big.hr); if (big.rt) { D2D1_SIZE_U s = big.rt->GetPixelSize(); printf(" size %ux%u max %u", s.width, s.height, big.rt->GetMaximumBitmapSize()); } puts("");
    if (!big.rt) return 1;
    int ys[] = {0, 5000, 16384 - VH, 16384 - 300, 16384 - 1, 16384, 20000, H - VH}, xs[] = {0, 16384 - VW, 16384 - 150, 16384, W - VW};
    for (int i = 0; i < 8; i++) for (int j = 0; j < 5; j++)
    {
        int y = ys[i], x = xs[j]; if (y < 0 || x < 0 || y + VH > H || x + VW > W) continue;
        SetWindowPos(big.h, 0, -x, -y, W, H, SWP_NOZORDER | SWP_NOACTIVATE); pump();
        HRESULT a = scene(big.rt, W, H, x, y, 0, 0), b = scene(ref.rt, W, H, x, y, x, y);
        DWORD *p = grab(big.h, x, y), *q = grab(ref.h, 0, 0); int n = 0, n2 = 0, mx = 0, flat = 1;
        for (int k = 0; k < VW * VH; k++) { int d = 0; for (int s = 0; s < 24; s += 8) d = max(d, abs((int)(p[k] >> s & 255) - (int)(q[k] >> s & 255))); if (d) n++; if (d > 16) n2++; mx = max(mx, d); if (q[k] != q[0]) flat = 0; }
        if (FAILED(a) || n2 || n > VW * VH / 500 || flat) bad++;
        printf("  view %5d,%5d EndDraw %08lx ref %08lx | pixels different %d, by more than 16 %d, largest %d%s\n", x, y, (long)a, (long)b, n, n2, mx, flat ? " REFERENCE EMPTY" : "");
        if (getenv("SAVE")) { char s[64]; sprintf(s, "C:\\t\\v%d_%d_a.bmp", x, y); save(s, p); sprintf(s, "C:\\t\\v%d_%d_b.bmp", x, y); save(s, q); }
        free(p); free(q); fflush(stdout);
    }
    printf("%s\n", bad ? "FAIL" : "PASS"); return bad;
}
