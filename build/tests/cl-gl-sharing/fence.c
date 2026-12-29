/* fence.c: is a GL fence seen as signaled from another thread's shared context? variants of what follows glFenceSync */
#include <windows.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <stdio.h>
static PFNGLFENCESYNCPROC fs; static PFNGLGETSYNCIVPROC gs;
static HDC mkdc(int w){HWND h=CreateWindowA("STATIC","f",WS_POPUP,0,0,w,w,0,0,0,0);HDC dc=GetDC(h);PIXELFORMATDESCRIPTOR pf={sizeof(pf),1,PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER,PFD_TYPE_RGBA,32};SetPixelFormat(dc,ChoosePixelFormat(dc,&pf),&pf);return dc;}
static HGLRC rcp; static GLsync S; static HANDLE go,done; static int ms;
static DWORD WINAPI poll(void*x){HDC dc=mkdc(64);wglMakeCurrent(dc,rcp);SetEvent(done);for(;;){WaitForSingleObject(go,INFINITE);DWORD t=GetTickCount();ms=-1;while(GetTickCount()-t<700){GLint v=0;GLsizei n=0;gs(S,GL_SYNC_STATUS,4,&n,&v);if(v==GL_SIGNALED){ms=GetTickCount()-t;break;}Sleep(5);}SetEvent(done);}}
int main(void){HDC a=mkdc(64),b=mkdc(64);HGLRC r1=wglCreateContext(a),r2=wglCreateContext(b);rcp=wglCreateContext(a);wglShareLists(r1,r2);wglShareLists(r1,rcp);wglMakeCurrent(a,r1);fs=(void*)wglGetProcAddress("glFenceSync");gs=(void*)wglGetProcAddress("glGetSynciv");printf("%s\n",glGetString(GL_RENDERER));
go=CreateEventA(0,0,0,0);done=CreateEventA(0,0,0,0);CreateThread(0,0,poll,0,0,0);WaitForSingleObject(done,INFINITE);
const char*nm[]={"glFlush","switch to another context (other DC)","switch to another context (same DC)","MakeCurrent(NULL)","MakeCurrent same context again","nothing (control)"};
for(int k=0;k<12;k++){int v=k%6;wglMakeCurrent(a,r1);if(k>=6){glClear(GL_COLOR_BUFFER_BIT);}S=fs(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
if(v==0)glFlush();if(v==1)wglMakeCurrent(b,r2);if(v==2)wglMakeCurrent(a,r2);if(v==3)wglMakeCurrent(0,0);if(v==4)wglMakeCurrent(a,r1);
SetEvent(go);WaitForSingleObject(done,INFINITE);printf("%s%s: %s (%d ms)\n",k>=6?"draw + fence, ":"fence, ",nm[v],ms<0?"NEVER signaled":"signaled",ms);wglMakeCurrent(a,r1);glFinish();}

{PFNGLCLIENTWAITSYNCPROC cw=(void*)wglGetProcAddress("glClientWaitSync");PFNGLISSYNCPROC is=(void*)wglGetProcAddress("glIsSync");GLint v=-7;GLsizei n=-7;glGetError();GLsync x=fs(GL_SYNC_GPU_COMMANDS_COMPLETE,0);glFinish();
gs(x,GL_SYNC_STATUS,4,&n,&v);printf("same thread after glFinish: status %x n %d err %x is %d\n",v,n,glGetError(),is(x));v=-7;gs(x,GL_SYNC_STATUS,1,&n,&v);printf("  bufSize 1: %x n %d\n",v,n);v=-7;gs(x,GL_OBJECT_TYPE,1,0,&v);printf("  type %x\n",v);printf("  ClientWaitSync %x\n",cw(x,1,1000000));
wglMakeCurrent(b,r2);v=-7;n=-7;gs(x,GL_SYNC_STATUS,4,&n,&v);printf("other shared context, same thread: %x n %d err %x is %d wait %x\n",v,n,glGetError(),is(x),cw(x,1,1000000));}
return 0;}
