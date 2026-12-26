/* dragmore.c KIND: other drags of a program whose windows come and go while a button is down.
   ole      press on a panel, DoDragDrop, drop on another window                olehide  the same, the panel is hidden when the drag starts
   menu     press on the main window opens a menu, drag to an item, release     menu2    click opens it, a click picks the item
   down     an owned popup hides itself at the press; the release goes to main  combo    a click opens a drop-down list box, a click picks an item
   Build: x86_64-w64-mingw32-gcc -O2 -o dragmore.exe dragmore.c -lgdi32 -luser32 -lole32 -luuid */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <ole2.h>
#include <stdio.h>
static HWND mainw,panel,other,cb; static const char *kind; static int overs,drops,dn,up,cmd,enters,leaves; static DWORD t0; static HRESULT oler=1; static POINT dropat;
#define IS(k) !strcmp(kind,k)
#define SAY(...) (printf(" %5lu ",GetTickCount()-t0),printf(__VA_ARGS__),fflush(stdout))
static HRESULT WINAPI qi(void *t,REFIID r,void **o){ *o=t; return S_OK; } static ULONG WINAPI ar(void *t){ return 2; }
static HRESULT WINAPI sq(IDropSource *t,BOOL esc,DWORD k){ return esc?DRAGDROP_S_CANCEL:(k&MK_LBUTTON)?S_OK:DRAGDROP_S_DROP; } static HRESULT WINAPI sf(IDropSource *t,DWORD e){ return DRAGDROP_S_USEDEFAULTCURSORS; }
static IDropSourceVtbl sv={(void*)qi,(void*)ar,(void*)ar,sq,sf}; static IDropSource src={&sv};
static HRESULT WINAPI te(IDropTarget *t,IDataObject *d,DWORD k,POINTL p,DWORD *e){ enters++; *e=DROPEFFECT_COPY; SAY("DragEnter %ld,%ld\n",p.x,p.y); return S_OK; } static HRESULT WINAPI to(IDropTarget *t,DWORD k,POINTL p,DWORD *e){ overs++; *e=DROPEFFECT_COPY; return S_OK; }
static HRESULT WINAPI tl(IDropTarget *t){ leaves++; return S_OK; } static HRESULT WINAPI td(IDropTarget *t,IDataObject *d,DWORD k,POINTL p,DWORD *e){ drops++; dropat.x=p.x; dropat.y=p.y; *e=DROPEFFECT_COPY; SAY("Drop %ld,%ld\n",p.x,p.y); return S_OK; }
static IDropTargetVtbl tv={(void*)qi,(void*)ar,(void*)ar,te,to,tl,td}; static IDropTarget tgt={&tv};
static void openmenu(HWND h){ HMENU m=CreatePopupMenu(); for(int i=1;i<9;i++){ char s[20]; sprintf(s,"menu item %d",i); AppendMenuA(m,0,i,s);} SAY("menu opens\n"); cmd=TrackPopupMenu(m,TPM_RETURNCMD,300,300,0,h,0); SAY("menu gone, command %d\n",cmd); DestroyMenu(m); }
static LRESULT CALLBACK wp(HWND h,UINT m,WPARAM w,LPARAM l){ static int busy; POINT p={(short)LOWORD(l),(short)HIWORD(l)};
 if(m==WM_MOUSEACTIVATE&&h!=mainw) return MA_NOACTIVATE;
 if(m==WM_LBUTTONDOWN||m==WM_LBUTTONUP){ ClientToScreen(h,&p); SAY("%s %s at %ld,%ld\n",m==WM_LBUTTONDOWN?"DOWN":"UP",h==mainw?"main":h==panel?"panel":"other",p.x,p.y); if(m==WM_LBUTTONDOWN) dn++; else up++; }
 if(m==WM_LBUTTONDOWN&&h==mainw&&strstr(kind,"menu")&&!cmd&&!busy){ busy=1; openmenu(h); return 0; }
 if(m==WM_LBUTTONDOWN&&h==panel&&IS("down")){ ShowWindow(panel,SW_HIDE); SAY("panel hidden\n"); return 0; }
 if(m==WM_MOUSEMOVE&&h==panel&&(w&MK_LBUTTON)&&!busy&&strstr(kind,"ole")){ IDataObject *d; DWORD e=0; busy=1; OleGetClipboard(&d); if(IS("olehide")){ ShowWindow(panel,SW_HIDE); SAY("panel hidden\n"); } SAY("DoDragDrop\n"); oler=DoDragDrop(d,&src,DROPEFFECT_COPY,&e); SAY("DoDragDrop gone %#lx effect %lu\n",oler,e); }
 if(m==WM_COMMAND&&HIWORD(w)==CBN_SELENDOK){ SAY("combo chose %d\n",(int)SendMessageA(cb,CB_GETCURSEL,0,0)); cmd=1+(int)SendMessageA(cb,CB_GETCURSEL,0,0); }
 if(m==WM_ERASEBKGND){ RECT r; GetClientRect(h,&r); HBRUSH b=CreateSolidBrush(h==panel?RGB(255,0,0):h==other?RGB(0,0,255):RGB(192,192,192)); FillRect((HDC)w,&r,b); DeleteObject(b); return 1; }
 return DefWindowProcA(h,m,w,l);}
static void pump(DWORD ms){ DWORD e=GetTickCount()+ms; MSG m; while((int)(e-GetTickCount())>0){ while(PeekMessageA(&m,0,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageA(&m);} MsgWaitForMultipleObjects(0,0,0,5,QS_ALLINPUT);} }
int main(int c,char **v){ kind=v[1]; WNDCLASSA wc={0}; wc.lpfnWndProc=wp; wc.lpszClassName="dragmore"; wc.hCursor=LoadCursorA(0,(char*)IDC_ARROW); RegisterClassA(&wc); OleInitialize(0);
 mainw=CreateWindowA("dragmore","dragmore main",WS_OVERLAPPEDWINDOW|WS_MAXIMIZE|WS_VISIBLE,0,0,1920,1080,0,0,0,0); pump(500);
 other=CreateWindowExA(WS_EX_NOACTIVATE,"dragmore","dragmore other",WS_POPUP|WS_VISIBLE,1000,500,500,400,mainw,0,0,0); RegisterDragDrop(other,&tgt);
 if(strstr(kind,"ole")||IS("down")) panel=CreateWindowExA(0,"dragmore","dragmore panel",WS_POPUP|WS_VISIBLE,200,200,400,300,mainw,0,0,0);
 if(IS("combo")){ POINT o={200,280}; ScreenToClient(mainw,&o); cb=CreateWindowA("combobox","",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,o.x,o.y,300,300,mainw,(HMENU)5,0,0); for(int i=1;i<9;i++) SendMessageA(cb,CB_ADDSTRING,0,(LPARAM)"list item"); }
 InvalidateRect(other,0,1); pump(700); printf("READY\n"); fflush(stdout); t0=GetTickCount(); pump(4200);
 BOOL st=!!(GetAsyncKeyState(VK_LBUTTON)&0x8000); if(strstr(kind,"ole")) printf("RESULT %s: DoDragDrop %#lx, enters %d overs %d leaves %d drops %d at %ld,%ld",kind,oler,enters,overs,leaves,drops,dropat.x,dropat.y); else printf("RESULT %s: down %d up %d chose %d",kind,dn,up,cmd); printf(", button %s after it\n",st?"DOWN":"up"); printf("PICTURE NOW\n"); fflush(stdout);
 dn=up=0; pump(2600); printf("NEXT click: down %d up %d\n",dn,up); return 0; }
