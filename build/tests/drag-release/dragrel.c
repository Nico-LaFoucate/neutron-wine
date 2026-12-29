/* dragrel.c KIND [BUTTON]: a drag as docking programs do it. A button goes down on a panel, the maximized main window takes the
   mouse capture and the panel is hidden while the button is down; the pointer goes on over another window and the button is released.
   With mouse capture Windows gives the main window every move and the release, whatever is hidden.
   own     the panel is an owned popup, hidden at the first move        cap   the same with a caption (the docking frame of Premiere)
   late    hidden when the pointer has left it                          back  hidden at the first move and shown again half way
   twice   hidden, shown, hidden                                        kid   it has a child with an OpenGL picture
   nest    it has an owned popup of its own                             top   it has no owner and covers the screen
   kidback kid, shown again half way
   follow  as cap, and a see-through window follows the pointer         stay  not hidden       kill  it is destroyed
   idle    only a second program to switch to
   Build: x86_64-w64-mingw32-gcc -O2 -o dragrel.exe dragrel.c -lgdi32 -luser32 -lopengl32 */
#define WINVER 0x0600
#define _WIN32_WINNT 0x0600
#include <windows.h>
#include <stdio.h>
#include <GL/gl.h>
static HWND mainw,panel,other,fol,kid; static const char *kind; static int btn,dn,up,moves,hid,vk,oth,shows; static POINT last,upat,at; static DWORD t0;
#define IS(k) !strcmp(kind,k)
static void hide(void){ if(IS("kill")) DestroyWindow(panel); else ShowWindow(panel,SW_HIDE); hid++; printf(" %5lu panel hidden\n",GetTickCount()-t0); fflush(stdout); }
static LRESULT CALLBACK wp(HWND h,UINT m,WPARAM w,LPARAM l){
 static const UINT D[4]={0,WM_LBUTTONDOWN,WM_MBUTTONDOWN,WM_RBUTTONDOWN}; int any=m==WM_LBUTTONDOWN||m==WM_MBUTTONDOWN||m==WM_RBUTTONDOWN||m==WM_LBUTTONUP||m==WM_MBUTTONUP||m==WM_RBUTTONUP; POINT p={(short)LOWORD(l),(short)HIWORD(l)};
 if(m==WM_MOUSEMOVE||any) ClientToScreen(h,&p);
 if(any){ printf(" %5lu %s %s at %ld,%ld keys %x\n",GetTickCount()-t0,m==D[btn]?"DOWN":m==D[btn]+1?"UP":"other button",h==mainw?"main":h==panel?"panel":h==other?"other":"?",p.x,p.y,(int)w); fflush(stdout); }
 if(m==WM_MOUSEACTIVATE) return MA_NOACTIVATE;
 if(m==D[btn]){ dn++; if(dn==1) at=p; if(dn==1&&(h==panel||h==kid)) SetCapture(mainw); return 0; }
 if(m==D[btn]+1){ up++; if(up==1){ upat=p; if(GetCapture()==mainw) ReleaseCapture(); } return 0; }
 if(m==WM_CAPTURECHANGED&&h==mainw){ printf(" %5lu capture gone\n",GetTickCount()-t0); fflush(stdout); }
 if(m==WM_MOUSEMOVE&&h==mainw&&dn==1&&!up&&GetCapture()==mainw&&(p.x!=last.x||p.y!=last.y)){ static int out; moves+=hid>0; last=p; if(fol) SetWindowPos(fol,HWND_TOP,p.x+8,p.y+8,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);
  if(IS("stay")) hid=1; else if(IS("late")){ if(p.x>1050&&!hid) hide(); } else if(!hid) hide();
  if((IS("back")||IS("twice")||IS("kidback"))&&hid==1&&!shows&&p.x>700){ shows++; ShowWindow(panel,SW_SHOWNA); printf(" %5lu panel shown again\n",GetTickCount()-t0); fflush(stdout); } if(IS("twice")&&shows==1&&hid==1&&p.x>900) hide(); }
 if(m==WM_ERASEBKGND){ RECT r; GetClientRect(h,&r); HBRUSH b=CreateSolidBrush(h==panel?RGB(255,0,0):h==other?RGB(0,0,255):h==fol?RGB(0,160,0):RGB(192,192,192)); FillRect((HDC)w,&r,b); DeleteObject(b); return 1; }
 return DefWindowProcA(h,m,w,l);}
static void pump(DWORD ms){ DWORD e=GetTickCount()+ms; MSG m; while((int)(e-GetTickCount())>0){ while(PeekMessageA(&m,0,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageA(&m);} MsgWaitForMultipleObjects(0,0,0,5,QS_ALLINPUT);} }
int main(int c,char **v){ static const int VK[4]={0,VK_LBUTTON,VK_MBUTTON,VK_RBUTTON}; kind=v[1]; btn=c>2?atoi(v[2]):1; vk=VK[btn]; WNDCLASSA wc={0}; wc.lpfnWndProc=wp; wc.lpszClassName="dragrel"; wc.hCursor=LoadCursorA(0,(char*)IDC_ARROW); wc.style=CS_OWNDC; RegisterClassA(&wc);
 int W=GetSystemMetrics(SM_CXSCREEN),H=GetSystemMetrics(SM_CYSCREEN); BOOL cap=IS("cap")||IS("follow"); /* not a borderless full-screen one: Wine clips the cursor to that */
 if(IS("idle")){ CreateWindowA("dragrel","dragrel idle",WS_OVERLAPPEDWINDOW|WS_VISIBLE,1350,60,500,300,0,0,0,0); printf("IDLE\n"); fflush(stdout); pump(20000); return 0; }
 mainw=CreateWindowA("dragrel","dragrel main",WS_OVERLAPPEDWINDOW|WS_MAXIMIZE|WS_VISIBLE,0,0,W,H,0,0,0,0); pump(500);
 other=CreateWindowExA(WS_EX_NOACTIVATE,"dragrel","dragrel other",WS_POPUP|WS_VISIBLE,1000,500,500,400,mainw,0,0,0);
 panel=CreateWindowExA(cap?0x180:0,"dragrel","dragrel panel",cap?0x96cc0000:WS_POPUP|WS_VISIBLE,IS("top")?0:200,IS("top")?0:200,IS("top")?W:400,IS("top")?H:300,IS("top")?0:mainw,0,0,0); ShowWindow(panel,SW_SHOWNA);
 if(IS("nest")) CreateWindowA("dragrel","dragrel nest",WS_POPUP|WS_VISIBLE,450,400,100,60,panel,0,0,0);
 if(cap&&IS("follow")){ fol=CreateWindowExA(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,"dragrel","dragrel follow",WS_POPUP,0,0,300,200,mainw,0,0,0); SetLayeredWindowAttributes(fol,0,128,LWA_ALPHA); }
 if(IS("kid")||IS("kidback")){ kid=CreateWindowA("dragrel","k",WS_CHILD|WS_VISIBLE,20,120,300,150,panel,0,0,0); HDC dc=GetDC(kid); PIXELFORMATDESCRIPTOR pf={sizeof(pf),1,PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER,0,32}; SetPixelFormat(dc,ChoosePixelFormat(dc,&pf),&pf); wglMakeCurrent(dc,wglCreateContext(dc)); for(int i=0;i<5;i++){glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);SwapBuffers(dc);pump(30);} }
 InvalidateRect(panel,0,1); InvalidateRect(other,0,1); if(fol) InvalidateRect(fol,0,1); pump(700); RECT r; GetWindowRect(panel,&r); printf("READY panel %ld,%ld\n",r.left,r.top); fflush(stdout); t0=GetTickCount();
 DWORD e=GetTickCount()+12000; int st=0; while((int)(e-GetTickCount())>0&&!up) pump(20); pump(150); st=!!(GetAsyncKeyState(vk)&0x8000);
 int late=dn>1; printf("RESULT %s %d: moves %d, release %s, %ld,%ld from the press, button %s after it\n",kind,btn,moves,!up?"LOST":late?"LOST, came with the next click":"yes",upat.x-at.x,upat.y-at.y,st?"DOWN":"up"); printf("PICTURE NOW\n"); fflush(stdout); pump(2400); int d2=dn,u2=up; printf("NEXT click: down %d up %d\n",d2-1,u2-1); return 0; }
