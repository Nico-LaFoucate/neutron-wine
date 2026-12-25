/* deadpost.c -- a message posted while its window is being destroyed. Windows never leaves it in the queue.
 * race: thread B posts to the current window all the time, thread A creates and destroys it, then peeks.
 * deadpost.exe MSG SECONDS ; MSG 1024 (WM_USER) or 0x8000000b (Wine's own message, hangs the peek) */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
static HWND volatile cur; static volatile LONG stop, beat, posted, refused; static UINT m;
static DWORD WINAPI poster(void *a){ while(!stop){ HWND h=cur; if(h){ if(PostMessageW(h,m,0,0)) posted++; else refused++; } } return 0; }
static DWORD WINAPI dog(void *a){ LONG last=-1; int same=0; while(!stop){ Sleep(500); if(beat==last){ if(++same>=10){ printf("HANG after %ld windows, posted %ld refused %ld\n",beat,posted,refused); fflush(stdout); ExitProcess(3);} } else same=0; last=beat; } return 0; }
int main(int c,char**v){ int i; DWORD t0; LONG dead=0; MSG msg; int sec;
 m=c>1?strtoul(v[1],0,0):WM_USER; sec=c>2?atoi(v[2]):15;
 for(i=0;i<3;i++) CreateThread(0,0,poster,0,0,0); CreateThread(0,0,dog,0,0,0); t0=GetTickCount();
 while(GetTickCount()-t0<sec*1000){ HWND h=CreateWindowExW(0,L"Static",0,0,0,0,0,0,HWND_MESSAGE,0,0,0);
  if(!h){ printf("no window %lu\n",GetLastError()); return 2; } cur=h; for(i=0;i<200;i++) YieldProcessor(); DestroyWindow(h);
  PeekMessageW(&msg,0,0,0,PM_NOREMOVE);
  while(PeekMessageW(&msg,0,0,0,PM_REMOVE)) if(msg.hwnd && !IsWindow(msg.hwnd)) dead++;
  beat++; }
 stop=1; printf("OK %ld windows, posted %ld refused %ld, messages for dead windows %ld\n",beat,posted,refused,dead); return 0; }
