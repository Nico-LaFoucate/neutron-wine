/* lookup.exe MODE SECONDS -- exception dispatch while two other threads load and unload DLLs (plain Windows calls only)
 *   n  throw through functions that use rbp as a frame register and functions that keep a heap pointer in it;
 *      copies of frames.dll (x1.dll to x8.dll) are loaded and freed. Every exception must reach its handler.
 *   c  as n, without DLL loading (control)      f, t  as n, with system DLLs; t without frame registers
 *   w  walk the frames as call_seh_handlers() does, and count missed lookups and lost handlers; cw = its control
 *   l  RtlLookupFunctionEntry() only
 *   b  a frame register that was overwritten before the exception: always "invalid frame" (test of the log lines) */
typedef unsigned long DW; typedef unsigned long long U64; typedef void *H; void use_bad(void); typedef long long I64;
#define IMP __declspec(dllimport)
IMP H GetStdHandle(DW); IMP int WriteFile(H,const void*,DW,DW*,void*); IMP void ExitProcess(unsigned); IMP const char *GetCommandLineA(void);
IMP H CreateThread(void*,U64,DW(*)(void*),void*,DW,DW*); IMP void Sleep(DW); IMP H LoadLibraryA(const char*); IMP int FreeLibrary(H); IMP H GetModuleHandleA(const char*); IMP void *GetProcAddress(H,const char*);
IMP void RaiseException(DW,DW,DW,const U64*); IMP void *RtlLookupFunctionEntry(U64,U64*,void*);
long _InterlockedIncrement(long volatile*); int _fltused=0; void *memset(void*d,int c,U64 n){char volatile*p=d;while(n--)*p++=c;return d;}
static volatile long stop; static long volatile loads,misses,throws,wrong; static U64 volatile looks; static long volatile per[16]; static U64 pcs[16]; static int npc;
static const char *dlls[]={"version.dll","mpr.dll","lz32.dll","cabinet.dll","wsock32.dll","msacm32.dll","netapi32.dll","psapi.dll"}, *near[]={"x1.dll","x2.dll","x3.dll","x4.dll","x5.dll","x6.dll","x7.dll","x8.dll"}; static int use_near;
static DW loader(void *a){ int i=(int)(U64)a*4; while(!stop){ H h=LoadLibraryA((use_near?near:dlls)[i++&7]); if(h){ FreeLibrary(h); _InterlockedIncrement(&loads);} } return 0; }
static DW looker(void *a){ long n=0,m=0; while(!stop){ for(int i=0;i<npc;i++){ U64 b; n++; if(!RtlLookupFunctionEntry(pcs[i],&b,0)) { m++; _InterlockedIncrement(&per[i]); } } } for(;m;m--)_InterlockedIncrement(&misses); looks+=n; return 0; }
void frame_reg(int,volatile int*); extern void (*hook)(void);
__declspec(noinline) static void deep(int n,volatile int *x){ volatile char pad[40]; pad[n]=n; if(!n){ U64 a[2]={1,2}; RaiseException(0xE0001234,0,2,a); } else deep(n-1,x); *x+=pad[n]; }
static DW thrower(void *a){ volatile int x=0; while(!stop){ int hit=0; __try { if(a)frame_reg(6,&x); else deep(8,&x); } __except(1) { hit=1; } if(!hit)_InterlockedIncrement(&wrong); _InterlockedIncrement(&throws); } return 0; }
IMP void RtlCaptureContext(void*); IMP void *RtlVirtualUnwind(DW,U64,U64,void*,void*,void**,U64*,void*); U64 __readgsqword(DW);
static long volatile walks,wok,winv,wend,wstat; static U64 volatile badframe,badlim,badbase; 
/* the loop of call_seh_handlers() without the handlers: walk this thread's own frames */
static H hfr; static long volatile mexe,mfr,moth; static int b0(U64 a,U64 b){return a>=b&&a<b+0x10000;}
static U64 target; /* return address of walkthread(): every thread has the same one; the real walk has a handler there */
static void walker(void){ __declspec(align(16)) char c0[1232],c[1232]; RtlCaptureContext(c0);
 U64 lim=__readgsqword(0x10),top=__readgsqword(8);
 while(!stop){ int miss=0,done=0,i; for(i=0;i<1232;i++)c[i]=c0[i]; for(i=0;i<200;i++){ U64 b=0,fr=0,rip=*(U64*)(c+0xf8); if(rip==target){done=1;break;} if(*(U64*)(c+0x98)+1024>=top)break; void*hd,*f=RtlLookupFunctionEntry(rip,&b,0); if(!f&&!miss++){ if(b0(rip,0x140000000ull))_InterlockedIncrement(&mexe); else if(b0(rip,(U64)hfr))_InterlockedIncrement(&mfr); else _InterlockedIncrement(&moth); }
   RtlVirtualUnwind(1,b,rip,f,c,&hd,&fr,0); if(!fr)break; if((fr&7)||fr<lim||fr>top){ _InterlockedIncrement(&winv); if(!badframe){badframe=fr;badlim=lim;badbase=top;} break; } if(*(U64*)(c+0x98)==top)break; }
   if(miss)_InterlockedIncrement(&wend); if(done&&!miss)_InterlockedIncrement(&wok); if(!done)_InterlockedIncrement(&wstat); } }
__declspec(noinline) static int below(int n,volatile int*x){ volatile char pad[96]; pad[n]=n; if(n) below(n-1,x); else { target=(U64)__builtin_return_address(0); frame_reg(6,x); } return *x+pad[n]; }
static DW walkthread(void*a){ volatile int x=0; return below(20,&x); }
IMP void *VirtualAlloc(void*,U64,DW,DW);
static char o[600]; static int on; static void hx(U64 v){for(int i=60;i>=0;i-=4)o[on++]="0123456789ABCDEF"[(v>>i)&15];} static void s(const char*p){while(*p)o[on++]=*p++;} static void d(U64 v){char b[20];int n=0;do b[n++]='0'+v%10;while(v/=10);while(n)o[on++]=b[--n];}
void start(void){ const char*c=GetCommandLineA(); int i=0; DW w; while(c[i])i++; int e=i; while(c[i-1]>='0'&&c[i-1]<='9')i--; int sec=0; for(int k=i;k<e;k++)sec=sec*10+c[k]-'0'; char mode=c[i-2]; { H m=hfr=LoadLibraryA("frames.dll");  } if(mode=='w'){ hook=walker; use_near=1; if(c[i-3]=='c')mode='k'; }  if(mode=='n'){use_near=1;mode='f';}
 static const char *f[][2]={{"ntdll.dll","RtlRaiseException"},{"ntdll.dll","LdrLoadDll"},{"kernelbase.dll","RaiseException"},{"kernelbase.dll","LoadLibraryExW"},{"kernel32.dll","CreateProcessA"},{"ucrtbase.dll","qsort"},{"advapi32.dll","CryptAcquireContextW"},{"sechost.dll","OpenServiceW"}};

 { U64 *m=VirtualAlloc((void*)0x300980000ull,0x20000,0x3000,4); if(!m) s("no memory at the test address "); else for(i=0;i<0x4000;i++) m[i]=0x300990000ull+i; } /* the value kept in rbp is a heap pointer */
 if(mode=='b'){ __try { use_bad(); } __except(1) { s("handled\n"); } if(o[0]=='h')WriteFile(GetStdHandle((DW)-11),o,on,&w,0); ExitProcess(3); }
 LoadLibraryA("ucrtbase.dll");LoadLibraryA("advapi32.dll");
 for(int k=0;k<8;k++){ H m=GetModuleHandleA(f[k][0]); void*p=m?GetProcAddress(m,f[k][1]):0; U64 b; if(p&&RtlLookupFunctionEntry((U64)p,&b,0)) pcs[npc++]=(U64)p; } pcs[npc++]=(U64)&start+20;
 for(int k=0;k<2&&mode!='c'&&mode!='k';k++)CreateThread(0,0,loader,(void*)(U64)k,0,&w); for(int k=0;k<3;k++)CreateThread(0,0,(mode=='w'||mode=='k')?walkthread:mode=='l'?looker:thrower,(void*)(U64)(mode!='t'),0,&w);
 Sleep(sec*1000); stop=1; Sleep(700); s("mode ");o[on++]=mode;s(" functions ");d(npc);s(" dll loads ");d(loads);s(" lookups ");d(looks);s(" MISSES ");d(misses);s(" throws ");d(throws);s(" WRONG ");d(wrong); if(mode=='w'||mode=='k'){s(" | walks complete ");d(wok);s(" walks with a missed lookup ");d(wend);s(" handler not reached ");d(wstat);s(" of these with an invalid frame ");d(winv);s(" | missed in exe ");d(mexe);s(" frames.dll ");d(mfr);s(" at ");hx((U64)hfr);s(" x1 ");hx((U64)LoadLibraryA("x1.dll"));s(" other ");d(moth);s(" first ");hx(badframe);s(" (");hx(badlim);s("-");hx(badbase);s(")");}if(misses){s(" per function");for(int k=0;k<npc;k++){s(" ");d(per[k]);}} s("\n"); WriteFile(GetStdHandle((DW)-11),o,on,&w,0); ExitProcess(misses||wrong); }
