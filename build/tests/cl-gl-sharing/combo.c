/* combo.c: (1) CL context with GL + D3D11 properties, objects of both; D3D11 alone; (2) fences: 3 threads with shared contexts, 60000 fences, group lifetime */
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <d3d11.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <stdio.h>
#include <stdint.h>
typedef intptr_t P; typedef void *H; typedef int I; typedef unsigned U;
#define F(r,n,a) typedef r (WINAPI *n##_t) a; static n##_t n
F(I,clGetPlatformIDs,(U,H*,U*)); F(I,clGetDeviceIDs,(H,uint64_t,U,H*,U*)); F(H,clCreateContext,(const P*,U,const H*,void*,void*,I*)); F(I,clReleaseContext,(H)); F(H,clCreateCommandQueue,(H,H,uint64_t,I*)); F(H,clCreateFromGLTexture,(H,uint64_t,GLenum,GLint,GLuint,I*)); F(I,clEnqueueAcquireGLObjects,(H,U,const H*,U,const H*,H*)); F(I,clEnqueueReleaseGLObjects,(H,U,const H*,U,const H*,H*));
F(I,clEnqueueCopyImage,(H,H,H,const size_t*,const size_t*,const size_t*,U,const H*,H*)); F(I,clReleaseMemObject,(H)); F(I,clFinish,(H)); F(H,clGetExtensionFunctionAddressForPlatform,(H,const char*));
typedef H (WINAPI *cft_t)(H,uint64_t,H,U,I*); typedef I (WINAPI *enq_t)(H,U,const H*,U,const H*,H*);
static PFNGLFENCESYNCPROC fs; static PFNGLGETSYNCIVPROC gs; static PFNGLCLIENTWAITSYNCPROC cw; static PFNGLDELETESYNCPROC ds;
static HDC mkdc(void){HWND h=CreateWindowA("STATIC","c",WS_POPUP,0,0,64,64,0,0,0,0);HDC dc=GetDC(h);PIXELFORMATDESCRIPTOR pf={sizeof(pf),1,PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER,PFD_TYPE_RGBA,32};SetPixelFormat(dc,ChoosePixelFormat(dc,&pf),&pf);return dc;}
#define N 256
static volatile GLsync slot[N]; static HGLRC rc[4]; static volatile LONG made,used,bad; static volatile int stop;
static DWORD WINAPI maker(void*x){wglMakeCurrent(mkdc(),rc[(INT_PTR)x]);for(int i=0;i<30000;i++){GLsync s=fs(GL_SYNC_GPU_COMMANDS_COMPLETE,0);if(!s||glGetError()){bad++;continue;}made++;if(i%64==0)glFlush();while(InterlockedCompareExchangePointer((void**)&slot[i%N],s,0)&&!stop)SwitchToThread();}glFinish();wglMakeCurrent(0,0);return 0;}
static DWORD WINAPI user(void*x){wglMakeCurrent(mkdc(),rc[3]);while(!stop||used<made){int any=0;for(int i=0;i<N;i++){GLsync s=InterlockedExchangePointer((void**)&slot[i],0);if(!s)continue;any=1;GLint v=0;gs(s,GL_OBJECT_TYPE,1,0,&v);if(v!=GL_SYNC_FENCE)bad++;ds(s);if(glGetError())bad++;v=0;gs(s,GL_SYNC_STATUS,1,0,&v);if(glGetError()!=GL_INVALID_VALUE)bad++;used++;}if(!any&&stop)break;}wglMakeCurrent(0,0);return 0;}
int main(void){HMODULE m=LoadLibraryA("opencl.dll");H p,d,c,q;I e;U n;
#define G(x) *(FARPROC*)&x=GetProcAddress(m,#x)
G(clGetPlatformIDs);G(clGetDeviceIDs);G(clCreateContext);G(clReleaseContext);G(clCreateCommandQueue);G(clCreateFromGLTexture);G(clEnqueueAcquireGLObjects);G(clEnqueueReleaseGLObjects);G(clEnqueueCopyImage);G(clReleaseMemObject);G(clFinish);G(clGetExtensionFunctionAddressForPlatform);
HDC dc=mkdc();for(int i=0;i<4;i++)rc[i]=wglCreateContext(dc);wglShareLists(rc[0],rc[1]);wglShareLists(rc[1],rc[2]);wglShareLists(rc[2],rc[3]);wglMakeCurrent(dc,rc[0]);
fs=(void*)wglGetProcAddress("glFenceSync");gs=(void*)wglGetProcAddress("glGetSynciv");cw=(void*)wglGetProcAddress("glClientWaitSync");ds=(void*)wglGetProcAddress("glDeleteSync");
ID3D11Device*dev;ID3D11DeviceContext*ic;HRESULT hr=D3D11CreateDevice(0,D3D_DRIVER_TYPE_HARDWARE,0,0,0,0,D3D11_SDK_VERSION,&dev,0,&ic);printf("d3d11 device %lx\n",hr);
clGetPlatformIDs(1,&p,0);if(clGetDeviceIDs(p,4,1,&d,&n)){puts("no GPU device");goto sync;}
P both[]={0x1084,(P)p,0x2008,(P)rc[0],0x200b,(P)dc,0x401d,(P)dev,0},only[]={0x1084,(P)p,0x401d,(P)dev,0};
c=clCreateContext(only,1,&d,0,0,&e);printf("D3D11 alone: %s %d\n",c?"ok":"NULL",e);if(c)clReleaseContext(c);
c=clCreateContext(both,1,&d,0,0,&e);printf("GL + D3D11: %s %d\n",c?"ok":"NULL",e);
if(c){q=clCreateCommandQueue(c,d,0,&e);static unsigned px[64*64],rb[64*64];for(int i=0;i<4096;i++)px[i]=i*2654435761u;GLuint t;glGenTextures(1,&t);glBindTexture(GL_TEXTURE_2D,t);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,64,64,0,GL_RGBA,GL_UNSIGNED_BYTE,px);
D3D11_TEXTURE2D_DESC td={64,64,1,1,DXGI_FORMAT_R8G8B8A8_UNORM,{1,0},D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE,0,0};ID3D11Texture2D*dt,*st;ID3D11Device_CreateTexture2D(dev,&td,0,&dt);td.Usage=D3D11_USAGE_STAGING;td.BindFlags=0;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;ID3D11Device_CreateTexture2D(dev,&td,0,&st);
cft_t cft=clGetExtensionFunctionAddressForPlatform(p,"clCreateFromD3D11Texture2DKHR");enq_t aq=clGetExtensionFunctionAddressForPlatform(p,"clEnqueueAcquireD3D11ObjectsKHR"),rl=clGetExtensionFunctionAddressForPlatform(p,"clEnqueueReleaseD3D11ObjectsKHR");
H g=clCreateFromGLTexture(c,4,GL_TEXTURE_2D,0,t,&e);printf("GL object %d, ",e);H x=cft?cft(c,1,dt,0,&e):0;printf("D3D11 object %d\n",e);
if(g&&x){size_t o[3]={0},r[3]={64,64,1};e=clEnqueueAcquireGLObjects(q,1,&g,0,0,0);e|=aq(q,1,&x,0,0,0);e|=clEnqueueCopyImage(q,g,x,o,o,r,0,0,0);e|=rl(q,1,&x,0,0,0);e|=clEnqueueReleaseGLObjects(q,1,&g,0,0,0);clFinish(q);
ID3D11DeviceContext_CopyResource(ic,(ID3D11Resource*)st,(ID3D11Resource*)dt);D3D11_MAPPED_SUBRESOURCE ms;ID3D11DeviceContext_Map(ic,(ID3D11Resource*)st,0,D3D11_MAP_READ,0,&ms);int ok=1;for(int y=0;y<64;y++)ok&=!memcmp((char*)ms.pData+y*ms.RowPitch,px+y*64,256);printf("GL texture -> CL -> D3D11 texture: err %d, pixels %s\n",e,ok?"equal":"DIFFERENT");}}
sync:;HANDLE h[3]={CreateThread(0,0,maker,(void*)1,0,0),CreateThread(0,0,maker,(void*)2,0,0),CreateThread(0,0,user,0,0,0)};DWORD t0=GetTickCount();WaitForMultipleObjects(2,h,1,60000);stop=1;WaitForSingleObject(h[2],20000);printf("fences made %ld used+deleted from another context %ld bad %ld, %lu ms\n",made,used,bad,GetTickCount()-t0);
wglMakeCurrent(dc,rc[0]);GLsync s=fs(GL_SYNC_GPU_COMMANDS_COMPLETE,0);glFinish();wglMakeCurrent(dc,rc[3]);BOOL del=wglDeleteContext(rc[0]);GLint v=0;gs(s,GL_SYNC_STATUS,1,0,&v);printf("fence after its own context is deleted (%d): %s\n",del,v==GL_SIGNALED?"still valid":"LOST");return 0;}
