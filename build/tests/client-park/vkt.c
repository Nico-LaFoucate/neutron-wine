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
   resize    the window is resized while presenting (swap chain made again when out of date)
   minimize  minimize / restore while presenting
   destroy   the window is destroyed while a second thread presents
   exit      the process exits while a second thread presents, window hidden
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
static int pace;
static double now(void){LARGE_INTEGER t;QueryPerformanceCounter(&t);return t.QuadPart*1000.0/qf.QuadPart;}
static void pump(void){MSG m;while(PeekMessageA(&m,0,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageA(&m);}}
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
 if(r<0){*e=r;return -1;} InterlockedIncrement(&frames); if(pace) Sleep(pace); return 1;}
static int phase(const char *name,double ms,int *err){
 double t0=now(),ma=0,mp=0; int n=0,to=0,re=0,e=0; while(now()-t0<ms){ pump(); int r=frame(&ma,&mp,&e); if(r>0)n++; else if(!r)to++; else { if(e!=VK_ERROR_OUT_OF_DATE_KHR||re++>400||mkchain()<0) break; e=0; } }
 double sec=(now()-t0)/1000; printf("%s %s %s: %d frames %.2f s = %.1f/s, longest acquire %.0f present %.0f ms, %d timeouts, %d new chains, error %d\n",mode,pm==VK_PRESENT_MODE_FIFO_KHR?"fifo":"mailbox",name,n,sec,n/sec,ma,mp,to,re,e); fflush(stdout); if(err)*err=e; return n;}
static DWORD WINAPI thr(void *a){ double ma=0,mp=0; int e=0,to=0,errs=0; while(!stop){ int r=frame(&ma,&mp,&e); if(!r)to++; if(r<0){ errs++; if(e==VK_ERROR_OUT_OF_DATE_KHR){ if(mkchain()<0) break; } else break; } }
 printf("%s thread: %ld frames, longest acquire %.0f present %.0f ms, %d timeouts, %d errors, last %d\n",mode,frames,ma,mp,to,errs,e); fflush(stdout); dead=1; return 0;}
int main(int c,char **v){
 mode=v[1]; pm=c>2&&!strcmp(v[2],"mailbox")?VK_PRESENT_MODE_MAILBOX_KHR:VK_PRESENT_MODE_FIFO_KHR; double S=(c>3?atof(v[3]):3)*1000; QueryPerformanceFrequency(&qf); if(getenv("VKT_PACE")) pace=atoi(getenv("VKT_PACE")); /* an application that draws at its own rate */
#define M(x) (!strcmp(mode,x))
 WNDCLASSA wc={0}; wc.lpfnWndProc=DefWindowProcA; wc.hInstance=GetModuleHandleA(0); wc.lpszClassName="vkt"; wc.hbrBackground=(HBRUSH)GetStockObject(LTGRAY_BRUSH); RegisterClassA(&wc);
 BOOL hid=M("hidden")||M("late")||M("child")||M("still")||M("exit"), kid=M("child")||M("reparent");
 HWND top=CreateWindowA("vkt","vkt one",WS_OVERLAPPEDWINDOW|(hid?0:WS_VISIBLE),60,60,500,400,0,0,wc.hInstance,0), top2=0, top3=0; w=top;
 if(M("reparent")){ top2=CreateWindowA("vkt","vkt two",WS_OVERLAPPEDWINDOW|WS_VISIBLE,700,60,500,400,0,0,wc.hInstance,0); top3=CreateWindowA("vkt","vkt three",WS_OVERLAPPEDWINDOW,700,560,500,400,0,0,wc.hInstance,0);}
 if(kid) w=CreateWindowA("vkt","c",WS_CHILD|WS_VISIBLE,40,40,300,200,top,0,wc.hInstance,0);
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
 if(M("hidden")||M("shown")){ if(M("shown"))color(0,1,0); P(mode,S); }
 else if(M("late")||M("child")){ P("hidden",S/2); ShowWindow(top,SW_SHOW); color(0,1,0); P("shown",S/2); }
 else if(M("still")){ double a=0,b=0; for(int i=0;i<3;i++) if(frame(&a,&b,&e)<0) bad=1; Sleep(300); ShowWindow(top,SW_SHOW); }
 else if(M("toggle")){ for(int i=0;i<10&&!bad;i++){ ShowWindow(top,SW_HIDE); color(1,0,0); P("hidden",150); ShowWindow(top,SW_SHOW); color(0,1,0); P("shown",150);} }
 else if(M("reparent")){ color(0,1,0); for(int i=0;i<6&&!bad;i++){ SetParent(w,top2); P("in two",250); SetParent(w,top3); P("in hidden three",250); SetParent(w,top); P("in one",250);} }
 else if(M("resize")){ color(0,1,0); for(int i=0;i<30&&!bad;i++){ SetWindowPos(top,0,0,0,400+(i%10)*30,300+(i%7)*30,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE); P("resize",100);} }
 else if(M("minimize")){ color(0,1,0); for(int i=0;i<4&&!bad;i++){ ShowWindow(top,SW_MINIMIZE); P("minimized",400); ShowWindow(top,SW_RESTORE); P("restored",400);} }
 else { HANDLE t=CreateThread(0,0,thr,0,0,0); color(0,1,0);
  if(M("race")){ double t0=now(); int k=0; while(now()-t0<S&&!dead){ ShowWindow(top,k++&1?SW_SHOW:SW_HIDE); pump(); Sleep(7);} ShowWindow(top,SW_SHOW); pump(); printf("race: %d switches\n",k); }
  else if(M("destroy")){ for(int i=0;i<30;i++){pump();Sleep(20);} DestroyWindow(top); printf("destroy: %ld frames before\n",frames); LONG x=frames; for(int i=0;i<50;i++){pump();Sleep(20);} printf("destroy: %ld frames in the second after\n",frames-x); }
  else { for(int i=0;i<50;i++){pump();Sleep(20);} printf("exit: leaving after %ld frames\n",frames); fflush(stdout); ExitProcess(0); }
  stop=1; if(WaitForSingleObject(t,4000)) { puts("thread HUNG"); bad=1; } }
 if(IsWindow(top)&&!M("hidden")){ if(!M("still")){ color(0,0,1); double a=0,b=0; for(int i=0;i<12;i++){ pump(); if(frame(&a,&b,&e)<0) mkchain(); } } printf("%s PICTURE NOW\n",mode); fflush(stdout); double t0=now(); while(now()-t0<(getenv("VKT_HOLD")?atof(getenv("VKT_HOLD")):1500)){pump();Sleep(20);} }
 printf("%s %s END %s\n",mode,pm==VK_PRESENT_MODE_FIFO_KHR?"fifo":"mailbox",bad?"WITH ERRORS":"ok"); fflush(stdout); ExitProcess(bad);}
