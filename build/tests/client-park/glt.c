/* glt MODE: OpenGL swaps, interval 1. late = 60 swaps hidden (red), then shown (green), then picture blue; toggle = hide/show 10x;
   swap = a child window moves between two visible toplevels 12x; hidemove = into a new floating window, that is hidden, and back, 3x */
#include <windows.h>
#include <GL/gl.h>
#include <stdio.h>
#include <string.h>
static double now(void){LARGE_INTEGER t,f;QueryPerformanceCounter(&t);QueryPerformanceFrequency(&f);return t.QuadPart*1000.0/f.QuadPart;}
static void pump(void){MSG m;while(PeekMessageA(&m,0,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageA(&m);}}
static HDC dc; static void run(const char*m,const char*n,int c,float r,float g,float b){double t=now(),x=0;for(int i=0;i<c;i++){pump();glClearColor(r,g,b,1);glClear(GL_COLOR_BUFFER_BIT);double a=now();SwapBuffers(dc);a=now()-a;if(a>x)x=a;}t=now()-t;printf("%s fifo %s: %d swaps %.0f ms, longest %.0f ms\n",m,n,c,t,x);fflush(stdout);}
int main(int c,char**v){WNDCLASSA wc={0};wc.style=CS_OWNDC;wc.lpfnWndProc=DefWindowProcA;wc.lpszClassName="glt";RegisterClassA(&wc);
 BOOL hm=!strcmp(v[1],"hidemove"), sw=hm||!strcmp(v[1],"swap"); HWND w=CreateWindowA("glt",sw?"vkt one":"glt",WS_OVERLAPPEDWINDOW|(sw?WS_VISIBLE:0),60,60,500,400,0,0,0,0),top[2]={w,0};
 if(sw){top[1]=CreateWindowA("glt","vkt two",WS_OVERLAPPEDWINDOW|WS_VISIBLE,700,60,500,400,0,0,0,0);w=CreateWindowA("glt","c",WS_CHILD|WS_VISIBLE,40,40,300,200,w,0,0,0);for(int i=0;i<15;i++){pump();Sleep(20);}}
 dc=GetDC(w);PIXELFORMATDESCRIPTOR p={sizeof p,1,PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER,PFD_TYPE_RGBA,32};SetPixelFormat(dc,ChoosePixelFormat(dc,&p),&p);
 HGLRC rc=wglCreateContext(dc);wglMakeCurrent(dc,rc);BOOL (WINAPI*si)(int)=(void*)wglGetProcAddress("wglSwapIntervalEXT");if(si)si(1);printf("%s on %s\n",v[1],glGetString(GL_RENDERER));
 if(!strcmp(v[1],"late")){run("late","hidden",60,1,0,0);ShowWindow(w,SW_SHOW);run("late","shown",60,0,1,0);}
 else if(sw){run("swap","in one",15,0,1,0);if(hm){DestroyWindow(top[1]);for(int i=0;i<3;i++){HWND t=CreateWindowA("glt","vkt float",WS_OVERLAPPEDWINDOW|WS_VISIBLE,700,60,500,400,0,0,0,0);SetParent(w,t);run(v[1],"in the floating window",15,0,1,0);ShowWindow(t,SW_HIDE);SetParent(w,top[0]);run(v[1],"back in one",15,0,1,0);DestroyWindow(t);}}
  else for(int i=0;i<12;i++){SetParent(w,top[!(i&1)]);run("swap",i&1?"in one":"in two",15,0,1,0);}}
 else for(int i=0;i<10;i++){ShowWindow(w,SW_HIDE);run(v[1],"hidden",10,1,0,0);ShowWindow(w,SW_SHOW);run(v[1],"shown",10,0,1,0);}
 run(v[1],"end",6,0,0,1);printf("%s PICTURE NOW\n",v[1]);fflush(stdout);double t=now();while(now()-t<1500){pump();Sleep(20);}printf("%s fifo END ok\n",v[1]);ExitProcess(0);}
