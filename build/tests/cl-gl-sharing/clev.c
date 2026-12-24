#include <windows.h>
#include <stdio.h>
#include <stdint.h>
typedef void *H; typedef int I; typedef unsigned U;
#define F(r,n,a) typedef r (WINAPI *n##_t) a; static n##_t n
F(I,clGetPlatformIDs,(U,H*,U*)); F(I,clGetDeviceIDs,(H,uint64_t,U,H*,U*)); F(H,clCreateContext,(void*,U,const H*,void*,void*,I*)); F(H,clCreateCommandQueue,(H,H,uint64_t,I*)); F(H,clCreateBuffer,(H,uint64_t,size_t,void*,I*));
F(I,clEnqueueReadBuffer,(H,H,U,size_t,size_t,void*,U,const H*,H*)); F(I,clSetEventCallback,(H,I,void*,void*)); F(I,clFlush,(H)); F(I,clReleaseEvent,(H)); F(I,clGetEventInfo,(H,U,size_t,void*,size_t*)); F(H,clCreateUserEvent,(H,I*)); F(I,clSetUserEventStatus,(H,I));
static volatile LONG n,bad; static HANDLE sem; static DWORD mainid;
static void WINAPI cb(H ev,I st,void*u){U t=0; if(clGetEventInfo(ev,0x11D3,4,&t,0)||t!=(U)(intptr_t)u||GetCurrentThreadId()==mainid){InterlockedIncrement(&bad);printf("bad: status %d wanted %d info %d\n",st,(I)(intptr_t)u,t);} InterlockedIncrement(&n); ReleaseSemaphore(sem,1,0);}
int main(void){HMODULE m=LoadLibraryA("opencl.dll");H p,d,c,q,b,e;I r;
#define G(x) *(FARPROC*)&x=GetProcAddress(m,#x)
G(clGetPlatformIDs);G(clGetDeviceIDs);G(clCreateContext);G(clCreateCommandQueue);G(clCreateBuffer);G(clEnqueueReadBuffer);G(clSetEventCallback);G(clFlush);G(clReleaseEvent);G(clGetEventInfo);G(clCreateUserEvent);G(clSetUserEventStatus);
mainid=GetCurrentThreadId();sem=CreateSemaphoreA(0,0,100000,0); clGetPlatformIDs(1,&p,0); if(clGetDeviceIDs(p,4,1,&d,0)){puts("no GPU device");return 2;} c=clCreateContext(0,1,&d,0,0,&r);q=clCreateCommandQueue(c,d,0,&r);b=clCreateBuffer(c,1,1<<20,0,&r); static char o[1<<20];
int set=0; LARGE_INTEGER f,t0,t1; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
for(int i=0;i<2000;i++){r=clEnqueueReadBuffer(q,b,0,0,4096,o,0,0,&e); r=clSetEventCallback(e,0,cb,0); if(r){printf("clSetEventCallback %d\n",r);return 1;} set++; clReleaseEvent(e); clFlush(q); if(i%4==0)WaitForSingleObject(sem,5000);}
for(int i=0;i<3000&&n<set;i++)Sleep(1); QueryPerformanceCounter(&t1);
H u=clCreateUserEvent(c,&r); r=clSetEventCallback(u,0,cb,(void*)(intptr_t)-14); clSetUserEventStatus(u,-14); Sleep(200); set++;
printf("NULL function: %d, bad event: %d\n",clSetEventCallback(u,0,0,0),clSetEventCallback(0,0,cb,0));
printf("callbacks %ld of %d, bad %ld, %.0f ms\nRESULT %s\n",n,set,bad,(t1.QuadPart-t0.QuadPart)*1000./f.QuadPart,n==set&&!bad?"ok":"FAILED");return 0;}
