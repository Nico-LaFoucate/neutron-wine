/* vkt MODE fifo|mailbox [SECONDS]: present clear-colored frames with Vulkan and time them, software Vulkan is enough.
   Phases print: name, frames presented, seconds, frames/s, longest acquire and present in ms, acquire timeouts.
   hidden    window never shown
   shown     visible from the start
   late      hidden phase, then shown
   child     visible child of a hidden parent, then the parent is shown
   still     3 frames while hidden (red), presenting stops, window shown: must show red
   toggle    hide / show 10 times while presenting on the same thread
   race      a second thread presents all the time, the main thread hides / shows every 7 ms
   reparent  a child moves between two visible toplevels, and to a hidden one
   swap      a child moves between two visible toplevels only
   via       as swap, but 250 ms in a hidden toplevel between the two
   undock    a child moves into a new toplevel and back, and the new one is destroyed in the same moment
   hideold   as undock, but the new one is hidden just before the child goes back, and destroyed later
   hideback  one such move, and then, by VKT_AFTER: nothing (it goes on presenting), "size" (the child is resized),
             "chain" (a new swapchain), "min" (its window is minimized and restored), "kid" (the child is hidden and
             shown), "top" (its window is hidden and shown): does a lost picture come back by itself?
   hiderev   the reverse: the main window is hidden and then its child moves into a shown floating window; must show blue there
   hidetwice as hideold, but the child goes on at once through a hidden and another shown window
   hideown   the child is in a window owned by window two; window two is hidden, then the child moves into window one
   twopan    two children, each with its own swap chain, in one floating window; that is hidden, then they move one after the other
   fourpan   four children with swap chains: two in a hidden window, one in a floating window that is hidden before it leaves, one
             shown. One comes, one goes, one is destroyed, all present all the time: frames and longest pause of each
   bounce    a child moves on (visible, hidden, visible toplevel) before anything is presented
   movehide  a child is hidden right after the move, and shown again
   movesize  a child gets another size right after the move
   movethr   a second thread presents all the time, the main thread moves the child every 60 ms
   hidethr   as movethr, but the window the child leaves is hidden first each time
   movekill  a child with its own swap chain is destroyed right after the move, ten times
   moveidle  a child moves once and nothing is presented after that: must show green in window two
   intoshown the child of a hidden window presents, then moves into a window that is already on screen
   kidlate   a hidden child of a shown window presents, then the child is shown
   kidtoggle a child of a shown window is hidden / shown while presenting
   resize    the window is resized while presenting (swap chain made again when out of date)
   minimize  minimize / restore while presenting
   destroy   the window is destroyed while a second thread presents
   exit      the process exits while a second thread presents, window hidden
   hold      shown 1 s, hidden for SECONDS (or VKT_HIDDEN), shown again
   covered   a second window as large as the screen lies over it for SECONDS, then goes away
   multi     three hidden windows, their swap chains presented in one call, then shown
   poll      hidden, acquire with timeout 0 and with 3 ms: counts the answers
   mm        minimized / restored three times, by MM_BY=app (ShowWindow), hide (SW_HIDE / SW_SHOW) or desk (prints DESK min /
             DESK restore and waits: the test script asks the compositor). MM_IDLE=1 no presents after the first picture,
             MM_MAX=1 maximized, MM_KID=1 the picture is in a child window, MM_DLG=1 with an owned dialog (magenta) and an
             owned borderless popup (yellow) open. MM_ROUNDS=N (default 3), MM_TWO=1 a second window without owner, MM_INPUT=1 the script clicks and types before
             and after the rounds. Prints SHOT before / SHOT after and the Win32 rects at both.
   VKT_NEWCHAIN=1 makes the swap chain again right after the window is shown (late, child).
   first picture = from ShowWindow until so many new frames were acquired that one of them has been on screen and was replaced.
   Colors: hidden phase red, shown phase green, end picture blue. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#define VK_NO_PROTOTYPES
#include "wine/vulkan.h"
#define FN(X) X(vkCreateInstance) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) X(vkCreateDevice) X(vkGetDeviceQueue) \
 X(vkCreateWin32SurfaceKHR) X(vkDestroySurfaceKHR) X(vkCreateSwapchainKHR) X(vkDestroySwapchainKHR) X(vkGetSwapchainImagesKHR) X(vkAcquireNextImageKHR) \
 X(vkQueuePresentKHR) X(vkCreateFence) X(vkWaitForFences) X(vkResetFences) X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) X(vkGetPhysicalDeviceSurfaceFormatsKHR) \
 X(vkGetPhysicalDeviceSurfaceSupportKHR) X(vkCreateCommandPool) X(vkAllocateCommandBuffers) X(vkBeginCommandBuffer) X(vkEndCommandBuffer) \
 X(vkCmdPipelineBarrier) X(vkCmdClearColorImage) X(vkQueueSubmit) X(vkQueueWaitIdle) X(vkDeviceWaitIdle)
#define D(n) static PFN_##n n;
FN(D)
static VkInstance inst; static VkPhysicalDevice pd; static VkDevice d; static VkQueue qu; static VkSurfaceKHR s; static VkSwapchainKHR ch;
static VkImage im[8]; static uint32_t nim; static VkFence f; static VkCommandBuffer cb; static VkPresentModeKHR pm; static HWND w; static const char *mode;
static VkExtent2D ext; static float col[4]={1,0,0,1}; static volatile LONG stop, frames, dead; static LARGE_INTEGER qf;
static int pace; static double tshow; static int nshow;
static double now(void){LARGE_INTEGER t;QueryPerformanceCounter(&t);return t.QuadPart*1000.0/qf.QuadPart;}
static void pump(void){MSG m;while(PeekMessageA(&m,0,0,0,PM_REMOVE)){if(getenv("MM_INPUT")){ if(m.message==WM_LBUTTONDOWN) printf("mm GOT click %d,%d\n",(short)LOWORD(m.lParam),(short)HIWORD(m.lParam)); if(m.message==WM_KEYDOWN) printf("mm GOT key %02x\n",(int)m.wParam); fflush(stdout); }TranslateMessage(&m);DispatchMessageA(&m);}}
static void color(float r,float g,float b){col[0]=r;col[1]=g;col[2]=b;}
static int mkchain(void){
 VkSurfaceCapabilitiesKHR cap; VkResult r=vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pd,s,&cap); if(r<0) return r;
 VkSurfaceFormatKHR fm[32]; uint32_t n=32; vkGetPhysicalDeviceSurfaceFormatsKHR(pd,s,&n,fm);
 VkSwapchainCreateInfoKHR sw={VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR}; sw.surface=s; sw.minImageCount=cap.minImageCount<3?3:cap.minImageCount;
 sw.imageFormat=fm[0].format; sw.imageColorSpace=fm[0].colorSpace; sw.imageExtent=cap.currentExtent;
 if(!sw.imageExtent.width||sw.imageExtent.width>9999){sw.imageExtent.width=300;sw.imageExtent.height=200;} ext=sw.imageExtent;
 sw.imageArrayLayers=1; sw.imageUsage=VK_IMAGE_USAGE_TRANSFER_DST_BIT; sw.preTransform=cap.currentTransform; sw.compositeAlpha=VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
 sw.presentMode=pm; sw.clipped=1; sw.oldSwapchain=ch; VkSwapchainKHR nc; r=vkCreateSwapchainKHR(d,&sw,0,&nc); if(r<0) return r;
 if(ch){vkDeviceWaitIdle(d);vkDestroySwapchainKHR(d,ch,0);} ch=nc; nim=8; vkGetSwapchainImagesKHR(d,ch,&nim,im); return 0;}
/* 1 presented, 0 timeout, -1 error (error in *e) */
static int frame(double *ma,double *mp,int *e){
 uint32_t k; double t=now(); VkResult r=vkAcquireNextImageKHR(d,ch,500000000ull,0,f,&k); double a=now()-t; if(a>*ma)*ma=a;
 if(r==VK_TIMEOUT||r==VK_NOT_READY) return 0; if(r<0){*e=r;return -1;}
 vkWaitForFences(d,1,&f,1,~0ull); vkResetFences(d,1,&f);
 VkCommandBufferBeginInfo bi={VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; vkBeginCommandBuffer(cb,&bi);
 VkImageMemoryBarrier b={VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER}; b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; b.image=im[k]; b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
 b.subresourceRange.aspectMask=1; b.subresourceRange.levelCount=1; b.subresourceRange.layerCount=1; vkCmdPipelineBarrier(cb,1,0x1000,0,0,0,0,0,1,&b);
 VkClearColorValue cv; memcpy(&cv,col,16); vkCmdClearColorImage(cb,im[k],VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&cv,1,&b.subresourceRange);
 b.oldLayout=b.newLayout; b.newLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR; b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT; b.dstAccessMask=0; vkCmdPipelineBarrier(cb,0x1000,0x2000,0,0,0,0,0,1,&b); vkEndCommandBuffer(cb);
 VkSubmitInfo si={VK_STRUCTURE_TYPE_SUBMIT_INFO}; si.commandBufferCount=1; si.pCommandBuffers=&cb; vkQueueSubmit(qu,1,&si,0); vkQueueWaitIdle(qu);
 VkPresentInfoKHR p={VK_STRUCTURE_TYPE_PRESENT_INFO_KHR}; p.swapchainCount=1; p.pSwapchains=&ch; p.pImageIndices=&k; t=now(); r=vkQueuePresentKHR(qu,&p); a=now()-t; if(a>*mp)*mp=a;
 if(r<0){*e=r;return -1;} InterlockedIncrement(&frames); if(tshow&&++nshow==(int)nim+2){ printf("%s first picture %.0f ms after ShowWindow\n",mode,now()-tshow); fflush(stdout); tshow=0; } if(pace) Sleep(pace); return 1;}
static int phase(const char *name,double ms,int *err){
 double t0=now(),ma=0,mp=0; int n=0,to=0,re=0,e=0; while(now()-t0<ms){ pump(); int r=frame(&ma,&mp,&e); if(r>0)n++; else if(!r)to++; else { if(e!=VK_ERROR_OUT_OF_DATE_KHR||re++>400||mkchain()<0) break; e=0; } }
 double sec=(now()-t0)/1000; printf("%s %s %s: %d frames %.2f s = %.1f/s, longest acquire %.0f present %.0f ms, %d timeouts, %d new chains, error %d\n",mode,pm==VK_PRESENT_MODE_FIFO_KHR?"fifo":"mailbox",name,n,sec,n/sec,ma,mp,to,re,e); fflush(stdout); if(err)*err=e; return n;}
/* three windows, one present call; ends the process */
static void multi(HINSTANCE hi,double S){
 HWND hw[3]; VkSurfaceKHR su[3]; VkSwapchainKHR sc[3]; VkImage mi[3][8]; 
 for(int i=0;i<3;i++){ hw[i]=CreateWindowA("vkt","vkt m",WS_OVERLAPPEDWINDOW,60+i*420,520,400,300,0,0,hi,0); VkWin32SurfaceCreateInfoKHR ci={VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR}; ci.hinstance=hi; ci.hwnd=hw[i]; vkCreateWin32SurfaceKHR(inst,&ci,0,&su[i]);
  VkBool32 sup; vkGetPhysicalDeviceSurfaceSupportKHR(pd,0,su[i],&sup); s=su[i]; ch=0; mkchain(); sc[i]=ch; memcpy(mi[i],im,sizeof(im)); }
 for(int ph=0;ph<2;ph++){ int n=0,to=0; double t0; if(ph){ for(int i=0;i<3;i++) ShowWindow(hw[i],SW_SHOW); color(0,1,0); } t0=now();
  while(now()-t0<S){ uint32_t k[3]; pump(); for(int i=0;i<3;i++){ VkResult r; while((r=vkAcquireNextImageKHR(d,sc[i],500000000ull,0,f,&k[i]))==VK_TIMEOUT||r==VK_NOT_READY) if(++to>20){puts("multi stuck");ExitProcess(1);} if(r<0){printf("multi acquire %d\n",r);ExitProcess(1);} vkWaitForFences(d,1,&f,1,~0ull); vkResetFences(d,1,&f); }
   VkCommandBufferBeginInfo bi={VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; vkBeginCommandBuffer(cb,&bi); VkClearColorValue cv; memcpy(&cv,col,16);
   for(int i=0;i<3;i++){ VkImageMemoryBarrier b={VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER}; b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; b.image=mi[i][k[i]]; b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT; b.subresourceRange.aspectMask=1; b.subresourceRange.levelCount=1; b.subresourceRange.layerCount=1;
    vkCmdPipelineBarrier(cb,1,0x1000,0,0,0,0,0,1,&b); vkCmdClearColorImage(cb,b.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&cv,1,&b.subresourceRange); b.oldLayout=b.newLayout; b.newLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR; b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT; b.dstAccessMask=0; vkCmdPipelineBarrier(cb,0x1000,0x2000,0,0,0,0,0,1,&b); }
   vkEndCommandBuffer(cb); VkSubmitInfo si={VK_STRUCTURE_TYPE_SUBMIT_INFO}; si.commandBufferCount=1; si.pCommandBuffers=&cb; vkQueueSubmit(qu,1,&si,0); vkQueueWaitIdle(qu);
   VkPresentInfoKHR p={VK_STRUCTURE_TYPE_PRESENT_INFO_KHR}; p.swapchainCount=3; p.pSwapchains=sc; p.pImageIndices=k; VkResult r=vkQueuePresentKHR(qu,&p); if(r<0){printf("multi present %d\n",r);ExitProcess(1);} n++; }
  printf("multi %s: %d frames = %.1f/s, %d timeouts\n",ph?"shown":"hidden",n,n*1000/(now()-t0),to); fflush(stdout); }
 printf("multi PICTURE NOW\n"); fflush(stdout); double t0=now(); while(now()-t0<1500){pump();Sleep(20);} printf("multi END ok\n"); fflush(stdout); ExitProcess(0); }
static void poll(double S){ for(int ph=0;ph<2;ph++){ int ok=0,nr=0,ot=0; double t0=now(),longest=0; while(now()-t0<S){ uint32_t k; double t=now(); pump(); VkResult r=vkAcquireNextImageKHR(d,ch,ph?3000000ull:0,0,f,&k); t=now()-t; if(t>longest)longest=t;
   if(r==(ph?VK_TIMEOUT:VK_NOT_READY)){nr++; if(!ph)Sleep(1); continue;} if(r<0||r==VK_TIMEOUT||r==VK_NOT_READY){ot++;continue;} vkWaitForFences(d,1,&f,1,~0ull); vkResetFences(d,1,&f);
   VkPresentInfoKHR p={VK_STRUCTURE_TYPE_PRESENT_INFO_KHR}; p.swapchainCount=1; p.pSwapchains=&ch; p.pImageIndices=&k; 
   VkCommandBufferBeginInfo bi={VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; vkBeginCommandBuffer(cb,&bi); VkImageMemoryBarrier b={VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER}; b.newLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR; b.image=im[k]; b.subresourceRange.aspectMask=1; b.subresourceRange.levelCount=1; b.subresourceRange.layerCount=1; vkCmdPipelineBarrier(cb,1,0x2000,0,0,0,0,0,1,&b); vkEndCommandBuffer(cb);
   VkSubmitInfo si={VK_STRUCTURE_TYPE_SUBMIT_INFO}; si.commandBufferCount=1; si.pCommandBuffers=&cb; vkQueueSubmit(qu,1,&si,0); vkQueueWaitIdle(qu); if(vkQueuePresentKHR(qu,&p)<0) ot++; else ok++; }
  printf("poll timeout %d ms: %.1f frames/s, %d times not ready, %d other answers, longest acquire %.1f ms\n",ph?3:0,ok*1000/S,nr,ot,longest); fflush(stdout);} }
static DWORD WINAPI thr(void *a){ double ma=0,mp=0; int e=0,to=0,errs=0; while(!stop){ int r=frame(&ma,&mp,&e); if(!r)to++; if(r<0){ errs++; if(e==VK_ERROR_OUT_OF_DATE_KHR){ if(mkchain()<0) break; } else break; } }
 printf("%s thread: %ld frames, longest acquire %.0f present %.0f ms, %d timeouts, %d errors, last %d\n",mode,frames,ma,mp,to,errs,e); fflush(stdout); dead=1; return 0;}
/* minimize and restore, see above */
static HWND mmo[2];
static void rects(const char *n,HWND t){ RECT a,b,c={0},e={0}; GetWindowRect(t,&a); GetClientRect(w,&b); if(mmo[0]){GetWindowRect(mmo[0],&c);GetWindowRect(mmo[1],&e);}
 printf("mm RECT %s window %ld,%ld %ldx%ld picture %ldx%ld iconic %d zoomed %d visible %d dialog %ld,%ld %ldx%ld popup %ld,%ld\n",n,a.left,a.top,a.right-a.left,a.bottom-a.top,b.right,b.bottom,IsIconic(t),IsZoomed(t),IsWindowVisible(t),c.left-a.left,c.top-a.top,c.right-c.left,c.bottom-c.top,e.left-a.left,e.top-a.top); fflush(stdout);}
static LRESULT CALLBACK oproc(HWND h,UINT m,WPARAM a,LPARAM b){ if(m==WM_ERASEBKGND){ RECT r; GetClientRect(h,&r); HBRUSH br=CreateSolidBrush(h==mmo[1]||(GetWindowLongA(h,GWL_STYLE)&WS_CAPTION)!=WS_CAPTION?RGB(255,255,0):RGB(255,0,255)); FillRect((HDC)a,&r,br); DeleteObject(br); return 1;} return DefWindowProcA(h,m,a,b);}
static int mmwait(int idle,double ms){ int e=0; double a=0,b=0,t0=now(); if(!idle){ phase("frames",ms,&e); return e; } while(now()-t0<ms){pump();Sleep(10);} return 0; }
static int mm(HWND top,HINSTANCE hi){ const char *by=getenv("MM_BY"); int idle=!!getenv("MM_IDLE"),bad=0; double a=0,b=0; int e=0;
 if(getenv("MM_DLG")){ WNDCLASSA wc={0}; wc.lpfnWndProc=oproc; wc.hInstance=hi; wc.lpszClassName="vkto"; RegisterClassA(&wc); RECT r; GetWindowRect(top,&r);
  mmo[0]=CreateWindowA("vkto","vkt dialog",WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_VISIBLE,r.left+120,r.top+120,200,140,top,0,hi,0); mmo[1]=CreateWindowA("vkto","",WS_POPUP|WS_VISIBLE,r.left+30,r.top+300,120,40,top,0,hi,0); }
 if(getenv("MM_TWO")) CreateWindowA("vkt","vkt two",WS_OVERLAPPEDWINDOW|WS_VISIBLE,1300,560,400,300,0,0,hi,0);
 color(0,1,0); bad|=mmwait(0,800); mkchain(); for(int i=0;i<5;i++) if(frame(&a,&b,&e)<0) mkchain(); bad|=mmwait(idle,300);
 rects("before",top); printf("mm SHOT before\n"); fflush(stdout); bad|=mmwait(idle,2000);
 if(getenv("MM_INPUT")){ printf("mm DESK input\n"); fflush(stdout); bad|=mmwait(idle,1800); }
 for(int i=0;i<(getenv("MM_ROUNDS")?atoi(getenv("MM_ROUNDS")):3)&&!bad;i++){
  if(getenv("MM_ROUNDS")) rects("round",top);
  if(!strcmp(by,"desk")){ printf("mm DESK min\n"); fflush(stdout); bad|=mmwait(idle,1300); if(!i) rects("minimized by the desktop",top); printf("mm DESK restore\n"); fflush(stdout); bad|=mmwait(idle,1300); }
  else { BOOL h=!strcmp(by,"hide"); ShowWindow(top,h?SW_HIDE:SW_MINIMIZE); bad|=mmwait(idle,400); ShowWindow(top,h?SW_SHOW:SW_RESTORE); bad|=mmwait(idle,600); } }
 if(getenv("MM_INPUT")){ printf("mm DESK input\n"); fflush(stdout); bad|=mmwait(idle,1800); }
 bad|=mmwait(idle,600); rects("after",top); printf("mm SHOT after\n"); fflush(stdout); bad|=mmwait(idle,getenv("VKT_HOLD")?atof(getenv("VKT_HOLD")):2000);
 printf("mm END %s\n",bad?"WITH ERRORS":"ok"); fflush(stdout); ExitProcess(!!bad); }
/* twopan, fourpan: several children with their own swap chains, one frame each in turn */
static struct pan{HWND w;VkSurfaceKHR s;VkSwapchainKHR ch;VkImage im[8];uint32_t nim;int on;} pn[4];
static void use(int i){ w=pn[i].w; s=pn[i].s; ch=pn[i].ch; nim=pn[i].nim; memcpy(im,pn[i].im,sizeof(im)); }
static void keep(int i){ pn[i].ch=ch; pn[i].nim=nim; memcpy(pn[i].im,im,sizeof(im)); }
static void mkpan(int i,HWND par,HINSTANCE hi){ pn[i].w=CreateWindowA("vkt","p",WS_CHILD|WS_VISIBLE,20+(i&1)*170,20+(i>>1)*120,140,90,par,0,hi,0); VkWin32SurfaceCreateInfoKHR ci={VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR}; ci.hinstance=hi; ci.hwnd=pn[i].w; vkCreateWin32SurfaceKHR(inst,&ci,0,&pn[i].s);
 VkBool32 sup; vkGetPhysicalDeviceSurfaceSupportKHR(pd,0,pn[i].s,&sup); w=pn[i].w; s=pn[i].s; ch=0; mkchain(); keep(i); pn[i].on=1; }
static int all(const char *n,double ms){ int k[4]={0},bad=0,e; double last[4],gap[4]={0},a=0,b=0,t0=now(); for(int i=0;i<4;i++) last[i]=t0;
 while(now()-t0<ms){ pump(); for(int i=0;i<4;i++) if(pn[i].on){ use(i); e=0; int r=frame(&a,&b,&e); if(r<0&&e==VK_ERROR_OUT_OF_DATE_KHR){ mkchain(); keep(i); } else if(r<0) bad=1; if(r>0){ k[i]++; if(now()-last[i]>gap[i]) gap[i]=now()-last[i]; last[i]=now(); } } }
 printf("%s %s:",mode,n); for(int i=0;i<4;i++) if(pn[i].on){ printf(" [%d] %d frames, pause %.0f ms",i,k[i],gap[i]); if(!k[i]) bad=1; } printf("%s\n",bad?" BAD":""); fflush(stdout); return bad; }
static int pans(HWND top,HWND hidden,HINSTANCE hi){ int bad=0; HWND t=CreateWindowA("vkt","vkt float",WS_OVERLAPPEDWINDOW|WS_VISIBLE,700,60,500,400,0,0,hi,0); color(0,1,0);
 if(!strcmp(mode,"twopan")){ mkpan(0,t,hi); mkpan(1,t,hi); bad|=all("both in the floating window",500); ShowWindow(t,SW_HIDE); SetParent(pn[0].w,top); bad|=all("one moved",400); SetParent(pn[1].w,top); bad|=all("both moved",400); }
 else { mkpan(0,hidden,hi); mkpan(1,hidden,hi); mkpan(2,t,hi); mkpan(3,top,hi); bad|=all("start",600); ShowWindow(t,SW_HIDE); SetParent(pn[2].w,top); bad|=all("2 left the hidden float",400);
  SetParent(pn[3].w,hidden); bad|=all("3 went into the hidden window",400); use(1); vkDeviceWaitIdle(d); vkDestroySwapchainKHR(d,ch,0); vkDestroySurfaceKHR(inst,s,0); pn[1].on=0; DestroyWindow(w); bad|=all("1 destroyed",400);
  SetParent(pn[0].w,top); bad|=all("0 shown",400); SetParent(pn[3].w,top); bad|=all("3 back",400); }
 color(0,0,1); bad|=all("end",250); printf("%s PICTURE NOW\n",mode); fflush(stdout); double t0=now(); while(now()-t0<1500){pump();Sleep(20);}
 printf("%s %s END %s\n",mode,pm==VK_PRESENT_MODE_FIFO_KHR?"fifo":"mailbox",bad?"WITH ERRORS":"ok"); fflush(stdout); ExitProcess(bad); }
int main(int c,char **v){
 mode=v[1]; pm=c>2&&!strcmp(v[2],"mailbox")?VK_PRESENT_MODE_MAILBOX_KHR:VK_PRESENT_MODE_FIFO_KHR; double S=(c>3?atof(v[3]):3)*1000; QueryPerformanceFrequency(&qf); if(getenv("VKT_PACE")) pace=atoi(getenv("VKT_PACE")); /* an application that draws at its own rate */
#define M(x) (!strcmp(mode,x))
 WNDCLASSA wc={0}; wc.lpfnWndProc=DefWindowProcA; wc.hInstance=GetModuleHandleA(0); wc.lpszClassName="vkt"; wc.hbrBackground=(HBRUSH)GetStockObject(LTGRAY_BRUSH); RegisterClassA(&wc);
 BOOL mv=M("swap")||M("via")||M("undock")||M("hideold")||M("hideback")||M("hiderev")||M("hidetwice")||M("hideown")||M("twopan")||M("fourpan")||M("bounce")||M("movehide")||M("movesize")||M("movethr")||M("hidethr")||M("movekill")||M("moveidle");
 BOOL hid=M("hidden")||M("multi")||M("poll")||M("late")||M("child")||M("still")||M("exit")||M("intoshown"), kid=M("child")||M("intoshown")||M("kidlate")||M("kidtoggle")||M("reparent")||mv||(M("mm")&&getenv("MM_KID"));
 HWND top=CreateWindowA("vkt","vkt one",WS_OVERLAPPEDWINDOW|(hid?0:WS_VISIBLE),60,60,500,400,0,0,wc.hInstance,0), top2=0, top3=0; w=top;
 if(M("intoshown")) top2=CreateWindowA("vkt","vkt two",WS_OVERLAPPEDWINDOW|WS_VISIBLE,700,60,500,400,0,0,wc.hInstance,0);
 if(M("reparent")||mv){ if(!M("undock")&&!M("hideold")&&!M("hideback")&&!M("hiderev")&&!M("twopan")&&!M("fourpan")) top2=CreateWindowA("vkt","vkt two",WS_OVERLAPPEDWINDOW|WS_VISIBLE,700,60,500,400,0,0,wc.hInstance,0); top3=CreateWindowA("vkt","vkt three",WS_OVERLAPPEDWINDOW,700,560,500,400,0,0,wc.hInstance,0);}
 if(M("mm")&&getenv("MM_MAX")) ShowWindow(top,SW_MAXIMIZE);
 if(kid) w=CreateWindowA("vkt","c",WS_CHILD|(M("kidlate")?0:WS_VISIBLE),40,40,300,200,top,0,wc.hInstance,0);
 for(int i=0;i<15;i++){pump();Sleep(20);}
 HMODULE h=LoadLibraryA("vulkan-1.dll"); PFN_vkGetInstanceProcAddr g=(PFN_vkGetInstanceProcAddr)GetProcAddress(h,"vkGetInstanceProcAddr");
 vkCreateInstance=(PFN_vkCreateInstance)g(0,"vkCreateInstance"); const char*ie[]={"VK_KHR_surface","VK_KHR_win32_surface"}; VkInstanceCreateInfo ic={VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ic.enabledExtensionCount=2; ic.ppEnabledExtensionNames=ie;
 int r=vkCreateInstance(&ic,0,&inst); if(r<0){printf("%s instance %d\n",mode,r);return 8;}
#define G(n) if(!(n=(PFN_##n)g(inst,#n))){puts("missing " #n);return 9;}
 FN(G)
 uint32_t n=1; vkEnumeratePhysicalDevices(inst,&n,&pd); if(!n){puts("no device");return 7;} VkPhysicalDeviceProperties pp; vkGetPhysicalDeviceProperties(pd,&pp);
 float q=1; VkDeviceQueueCreateInfo qc={VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}; qc.queueCount=1; qc.pQueuePriorities=&q; const char*de[]={"VK_KHR_swapchain"}; VkDeviceCreateInfo dc={VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO}; dc.queueCreateInfoCount=1; dc.pQueueCreateInfos=&qc; dc.enabledExtensionCount=1; dc.ppEnabledExtensionNames=de;
 if((r=vkCreateDevice(pd,&dc,0,&d))<0){printf("%s device %d\n",mode,r);return 8;} vkGetDeviceQueue(d,0,0,&qu);
 VkWin32SurfaceCreateInfoKHR sc={VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR}; sc.hinstance=wc.hInstance; sc.hwnd=w; if((r=vkCreateWin32SurfaceKHR(inst,&sc,0,&s))<0){printf("%s surface %d\n",mode,r);return 8;}
 VkBool32 sup; vkGetPhysicalDeviceSurfaceSupportKHR(pd,0,s,&sup); if((r=mkchain())<0){printf("%s swapchain %d\n",mode,r);return 8;}
 VkFenceCreateInfo fc={VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; vkCreateFence(d,&fc,0,&f); VkCommandPoolCreateInfo pc={VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; pc.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; VkCommandPool cp; vkCreateCommandPool(d,&pc,0,&cp);
 VkCommandBufferAllocateInfo ca={VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO}; ca.commandPool=cp; ca.commandBufferCount=1; vkAllocateCommandBuffers(d,&ca,&cb);
 printf("%s on %s, %u images\n",mode,pp.deviceName,nim); fflush(stdout); int bad=0,e;
#define P(nm,ms) do{phase(nm,ms,&e); if(e)bad=1;}while(0)
  if(M("mm")) return mm(top,wc.hInstance);
 if(M("twopan")||M("fourpan")){ DestroyWindow(w); vkDeviceWaitIdle(d); vkDestroySwapchainKHR(d,ch,0); vkDestroySurfaceKHR(inst,s,0); return pans(top,top3,wc.hInstance); }
 if(M("multi")) multi(wc.hInstance,S/2);
 if(M("poll")){ poll(S/2); printf("poll END ok\n"); fflush(stdout); ExitProcess(0); }
 if(M("hidden")||M("shown")){ if(M("shown"))color(0,1,0); P(mode,S); }
 else if(M("late")||M("child")){ P("hidden",getenv("VKT_HIDDEN")?atof(getenv("VKT_HIDDEN"))*1000:S/2); tshow=now(); ShowWindow(top,SW_SHOW); if(getenv("VKT_NEWCHAIN")) mkchain(); color(0,1,0); P("shown",S/2); }
 else if(M("still")){ double a=0,b=0; for(int i=0;i<3;i++) if(frame(&a,&b,&e)<0) bad=1; Sleep(300); ShowWindow(top,SW_SHOW); }
 else if(M("toggle")){ for(int i=0;i<10&&!bad;i++){ ShowWindow(top,SW_HIDE); color(1,0,0); P("hidden",getenv("VKT_PHASE")?atof(getenv("VKT_PHASE")):150); ShowWindow(top,SW_SHOW); color(0,1,0); P("shown",150);} }
 else if(M("reparent")){ color(0,1,0); for(int i=0;i<6&&!bad;i++){ SetParent(w,top2); P("in two",250); SetParent(w,top3); P("in hidden three",250); SetParent(w,top); P("in one",250);} }
 else if(M("swap")){ color(0,1,0); for(int i=0;i<6&&!bad;i++){ SetParent(w,top2); P("in two",250); SetParent(w,top); P("in one",250);} }
 else if(M("via")){ color(0,1,0); for(int i=0;i<4&&!bad;i++){ SetParent(w,top3); P("in hidden three",250); SetParent(w,top2); P("in two",250); SetParent(w,top3); P("in hidden three",250); SetParent(w,top); P("in one",250);} }
 else if(M("undock")||M("hideold")){ color(0,1,0); for(int i=0;i<6&&!bad;i++){ HWND t=CreateWindowA("vkt","vkt float",WS_OVERLAPPEDWINDOW|WS_VISIBLE,700,60,500,400,0,0,wc.hInstance,0); P("in one",200); SetParent(w,t); P("in the new one",250); if(M("hideold")) ShowWindow(t,SW_HIDE); SetParent(w,top); if(M("undock")) DestroyWindow(t); P("back in one",250); if(IsWindow(t)) DestroyWindow(t);} }
 else if(M("hideback")){ const char *a=getenv("VKT_AFTER"); if(!a) a=""; color(0,1,0); HWND t=CreateWindowA("vkt","vkt float",WS_OVERLAPPEDWINDOW|WS_VISIBLE,700,60,500,400,0,0,wc.hInstance,0); P("in one",300); SetParent(w,t); P("in the new one",400);
  ShowWindow(t,SW_HIDE); SetParent(w,top); P("back in one",800);
  if(!strcmp(a,"size")){ SetWindowPos(w,0,40,40,300,180,SWP_NOZORDER|SWP_NOACTIVATE); mkchain(); P("resized",400); SetWindowPos(w,0,40,40,300,200,SWP_NOZORDER|SWP_NOACTIVATE); mkchain(); }
  if(!strcmp(a,"chain")) mkchain();
  if(!strcmp(a,"min")){ ShowWindow(top,SW_MINIMIZE); P("minimized",800); ShowWindow(top,SW_RESTORE); }
  if(!strcmp(a,"kid")){ ShowWindow(w,SW_HIDE); P("child hidden",400); ShowWindow(w,SW_SHOW); }
  if(!strcmp(a,"top")){ ShowWindow(top,SW_HIDE); P("hidden",400); ShowWindow(top,SW_SHOW); }
  P("afterwards",800); }
 else if(M("hiderev")){ color(0,1,0); HWND t=CreateWindowA("vkt","vkt float",WS_OVERLAPPEDWINDOW|WS_VISIBLE,700,60,500,400,0,0,wc.hInstance,0); P("in one",300); ShowWindow(top,SW_HIDE); SetParent(w,t); P("in the floating one",500); }
 else if(M("hidetwice")){ color(0,1,0); for(int i=0;i<3&&!bad;i++){ HWND t=CreateWindowA("vkt","vkt float",WS_OVERLAPPEDWINDOW|WS_VISIBLE,700,60,500,400,0,0,wc.hInstance,0); SetParent(w,t); P("in the new one",300); ShowWindow(t,SW_HIDE); SetParent(w,top3); if(i&1) P("in hidden three",150); SetParent(w,top2); if(i&2) P("in two",150); SetParent(w,top); P("back in one",300); DestroyWindow(t);} }
 else if(M("hideown")){ color(0,1,0); HWND o=CreateWindowA("vkt","vkt owned",WS_POPUP|WS_VISIBLE,760,140,360,260,top2,0,wc.hInstance,0); P("in one",200); SetParent(w,o); P("in the owned one",400); ShowWindow(top2,SW_HIDE); SetParent(w,top); P("back in one",500); }
 else if(M("bounce")){ color(0,1,0); for(int i=0;i<6&&!bad;i++){ SetParent(w,top2); SetParent(w,top3); SetParent(w,top2); P("in two",250); SetParent(w,top3); SetParent(w,top); P("in one",250); SetParent(w,top2); SetParent(w,top); P("back in one",100);} }
 else if(M("movehide")){ color(0,1,0); for(int i=0;i<6&&!bad;i++){ HWND t=i&1?top:top2; SetParent(w,t); ShowWindow(w,SW_HIDE); P("hidden",i&2?250:30); ShowWindow(w,SW_SHOW); P("shown",250);} }
 else if(M("movesize")){ color(0,1,0); for(int i=0;i<6&&!bad;i++){ HWND t=i&1?top:top2; SetParent(w,t); SetWindowPos(w,0,40,40,i&1?300:360,i&1?200:260,SWP_NOZORDER|SWP_NOACTIVATE); mkchain(); P("moved",250);} }
 else if(M("movekill")){ color(0,1,0); VkSurfaceKHR s0=s; VkSwapchainKHR c0=ch; HWND w0=w; for(int i=0;i<10&&!bad;i++){ w=CreateWindowA("vkt","k",WS_CHILD|WS_VISIBLE,40,260,120,80,top,0,wc.hInstance,0); sc.hwnd=w; vkCreateWin32SurfaceKHR(inst,&sc,0,&s); vkGetPhysicalDeviceSurfaceSupportKHR(pd,0,s,&sup); ch=0; if(mkchain()<0) bad=1; P("own chain",150);
   SetParent(w,top2); if(i&1){ int e2; double a=0,b=0; frame(&a,&b,&e2); } if(i&2) DestroyWindow(w); vkDeviceWaitIdle(d); vkDestroySwapchainKHR(d,ch,0); vkDestroySurfaceKHR(inst,s,0); if(!(i&2)) DestroyWindow(w); }
  w=w0; s=s0; ch=c0; nim=8; vkGetSwapchainImagesKHR(d,ch,&nim,im); mkchain(); }
 else if(M("moveidle")){ color(0,1,0); P("in one",400); SetParent(w,top2); }
 else if(M("intoshown")){ P("in hidden one",600); SetParent(w,top2); color(0,1,0); P("in shown two",1000); }
 else if(M("kidlate")){ P("child hidden",600); ShowWindow(w,SW_SHOW); color(0,1,0); P("child shown",1000); }
 else if(M("kidtoggle")){ for(int i=0;i<6&&!bad;i++){ ShowWindow(w,SW_HIDE); color(1,0,0); P("child hidden",250); ShowWindow(w,SW_SHOW); color(0,1,0); P("child shown",250);} }
 else if(M("hold")){ color(0,1,0); P("shown first",1000); ShowWindow(top,SW_HIDE); color(1,0,0); P("hidden",getenv("VKT_HIDDEN")?atof(getenv("VKT_HIDDEN"))*1000:S); tshow=now(); ShowWindow(top,SW_SHOW); color(0,1,0); P("shown again",1000); }
 else if(M("covered")){ color(0,1,0); P("in view",700); HWND o=CreateWindowA("vkt","cover",WS_POPUP|WS_VISIBLE,0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN),0,0,wc.hInstance,0); SetForegroundWindow(o); P("settling",500); P("covered",S); DestroyWindow(o); SetForegroundWindow(top); P("in view again",1000); }
 else if(M("resize")){ color(0,1,0); for(int i=0;i<30&&!bad;i++){ SetWindowPos(top,0,0,0,400+(i%10)*30,300+(i%7)*30,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE); P("resize",100);} }
 else if(M("minimize")){ color(0,1,0); for(int i=0;i<4&&!bad;i++){ ShowWindow(top,SW_MINIMIZE); P("minimized",400); ShowWindow(top,SW_RESTORE); P("restored",400);} }
 else { HANDLE t=CreateThread(0,0,thr,0,0,0); color(0,1,0);
  if(M("movethr")){ double t0=now(); int k=0; while(now()-t0<S&&!dead){ SetParent(w,k++&1?top:top2); double t1=now(); while(now()-t1<60){pump();Sleep(2);} } SetParent(w,top); printf("movethr: %d moves\n",k); }
  else if(M("hidethr")){ double t0=now(); int k=0; while(now()-t0<S&&!dead){ HWND a=k&1?top2:top, b=k&1?top:top2; k++; ShowWindow(a,SW_HIDE); SetParent(w,b); double t1=now(); while(now()-t1<60){pump();Sleep(2);} ShowWindow(a,SW_SHOWNA); while(now()-t1<100){pump();Sleep(2);} } SetParent(w,top); printf("hidethr: %d moves\n",k); }
  else if(M("race")){ double t0=now(); int k=0; while(now()-t0<S&&!dead){ ShowWindow(top,k++&1?SW_SHOW:SW_HIDE); pump(); Sleep(7);} ShowWindow(top,SW_SHOW); pump(); printf("race: %d switches\n",k); }
  else if(M("destroy")){ for(int i=0;i<30;i++){pump();Sleep(20);} DestroyWindow(top); printf("destroy: %ld frames before\n",frames); LONG x=frames; for(int i=0;i<50;i++){pump();Sleep(20);} printf("destroy: %ld frames in the second after\n",frames-x); }
  else { for(int i=0;i<50;i++){pump();Sleep(20);} printf("exit: leaving after %ld frames\n",frames); fflush(stdout); ExitProcess(0); }
  stop=1; if(WaitForSingleObject(t,4000)) { puts("thread HUNG"); bad=1; } }
 if(IsWindow(top)&&!M("hidden")){ if(!M("still")&&!M("moveidle")){ color(0,0,1); double a=0,b=0; for(int i=0;i<12;i++){ pump(); if(frame(&a,&b,&e)<0) mkchain(); } } printf("%s PICTURE NOW\n",mode); fflush(stdout); double t0=now(); while(now()-t0<(getenv("VKT_HOLD")?atof(getenv("VKT_HOLD")):1500)){pump();Sleep(20);} }
 printf("%s %s END %s\n",mode,pm==VK_PRESENT_MODE_FIFO_KHR?"fifo":"mailbox",bad?"WITH ERRORS":"ok"); fflush(stdout); ExitProcess(bad);}
