/* dxt MODE blt|flip INTERVAL [SECONDS] -- D3D11 presents to a hidden window, then to the same window shown. Runs on Windows as it is.
   late      never shown for SECONDS, then ShowWindow
   child     visible child of a hidden parent, then the parent is shown
   toggle    shown, hidden, shown
   minimize  shown, minimized, restored
   DXT_PACE=1 sleeps 16 ms after a present that was reported occluded: without it the loop queues about 100000 clears while minimized,
   and the first present after the restore takes 30 s on software rendering.
   DXT_LATENCY=N sets the maximum frame latency.
   Prints presents per second, the longest Present call, the status Present returned last. Colors: not visible red, visible green. */
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <stdio.h>
#include <string.h>
static LARGE_INTEGER qf; static ID3D11DeviceContext *cx; static ID3D11Device *dv; static IDXGISwapChain1 *sc; static const char *mode; static UINT iv; static BOOL flip;
static double now(void){LARGE_INTEGER t;QueryPerformanceCounter(&t);return t.QuadPart*1000.0/qf.QuadPart;}
static void pump(void){MSG m;while(PeekMessageA(&m,0,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageA(&m);}}
static void phase(const char *name,double ms,BOOL vis){
 float red[4]={1,0,0,1},green[4]={0,1,0,1}; double t0=now(),mp=0,f5=0; int n=0; HRESULT hr=0;
 while(now()-t0<ms){ pump(); ID3D11Texture2D *t; ID3D11RenderTargetView *v; if(FAILED(hr=IDXGISwapChain1_GetBuffer(sc,0,&IID_ID3D11Texture2D,(void**)&t))) break;
  ID3D11Device_CreateRenderTargetView(dv,(ID3D11Resource*)t,0,&v); ID3D11DeviceContext_ClearRenderTargetView(cx,v,vis?green:red); ID3D11RenderTargetView_Release(v); ID3D11Texture2D_Release(t);
  double a=now(); hr=IDXGISwapChain1_Present(sc,iv,0); a=now()-a; if(a>mp)mp=a; if(FAILED(hr)) break; if(hr==(HRESULT)0x087a0001&&getenv("DXT_PACE")) Sleep(16); if(++n==6)f5=now()-t0; }
 printf("%s %s %u %s: %.1f/s, sixth present done after %.0f ms, longest %.0f ms, status %08lx\n",mode,flip?"flip":"blt",iv,name,n*1000/(now()-t0),f5,mp,(unsigned long)hr); fflush(stdout);}
int main(int c,char **v){
 if(c<4){puts("dxt late|child|toggle|minimize blt|flip INTERVAL [SECONDS]");return 2;}
 mode=v[1]; flip=!strcmp(v[2],"flip"); iv=atoi(v[3]); double S=(c>4?atof(v[4]):1.5)*1000; QueryPerformanceFrequency(&qf);
 WNDCLASSA wc={0}; wc.lpfnWndProc=DefWindowProcA; wc.hInstance=GetModuleHandleA(0); wc.lpszClassName="dxt"; wc.hbrBackground=(HBRUSH)GetStockObject(LTGRAY_BRUSH); RegisterClassA(&wc);
 BOOL hid=!strcmp(mode,"late")||!strcmp(mode,"child"); HWND top=CreateWindowA("dxt","dxt",WS_OVERLAPPEDWINDOW|(hid?0:WS_VISIBLE),60,60,500,400,0,0,wc.hInstance,0),w=top;
 if(!strcmp(mode,"child")) w=CreateWindowA("dxt","c",WS_CHILD|WS_VISIBLE,40,40,300,200,top,0,wc.hInstance,0);
 for(int i=0;i<15;i++){pump();Sleep(20);}
 D3D_FEATURE_LEVEL fl; HRESULT hr=D3D11CreateDevice(0,D3D_DRIVER_TYPE_HARDWARE,0,0,0,0,D3D11_SDK_VERSION,&dv,&fl,&cx); if(FAILED(hr)){printf("device %08lx\n",(unsigned long)hr);return 1;}
 IDXGIDevice *dd; IDXGIAdapter *ad; IDXGIFactory2 *fa; ID3D11Device_QueryInterface(dv,&IID_IDXGIDevice,(void**)&dd); IDXGIDevice_GetAdapter(dd,&ad); DXGI_ADAPTER_DESC de; IDXGIAdapter_GetDesc(ad,&de); printf("%s on %ls\n",mode,de.Description); IDXGIAdapter_GetParent(ad,&IID_IDXGIFactory2,(void**)&fa);
 if(getenv("DXT_LATENCY")){ IDXGIDevice1 *d1; ID3D11Device_QueryInterface(dv,&IID_IDXGIDevice1,(void**)&d1); IDXGIDevice1_SetMaximumFrameLatency(d1,atoi(getenv("DXT_LATENCY"))); }
 DXGI_SWAP_CHAIN_DESC1 sd={0}; sd.Format=DXGI_FORMAT_B8G8R8A8_UNORM; sd.SampleDesc.Count=1; sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount=flip?2:1; sd.SwapEffect=flip?DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL:DXGI_SWAP_EFFECT_DISCARD;
 if(FAILED(hr=IDXGIFactory2_CreateSwapChainForHwnd(fa,(IUnknown*)dv,w,&sd,0,0,&sc))){printf("swap chain %08lx\n",(unsigned long)hr);return 1;}
 if(hid){ phase("hidden",S,0); ShowWindow(top,SW_SHOW); phase("shown",1500,1); }
 else { BOOL mi=!strcmp(mode,"minimize"); phase("shown first",1000,1); ShowWindow(top,mi?SW_MINIMIZE:SW_HIDE); phase(mi?"minimized":"hidden",S,0); ShowWindow(top,mi?SW_RESTORE:SW_SHOW); phase("shown again",1500,1); }
 printf("%s PICTURE NOW\n",mode); fflush(stdout); double t0=now(); while(now()-t0<1500){pump();Sleep(20);} printf("%s END ok\n",mode); fflush(stdout); ExitProcess(0);}
