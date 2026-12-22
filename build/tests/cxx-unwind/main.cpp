// Driver. t.exe [first cell]: prints "cell N name versions : events". Every step exists with v3 and v4 tables.
typedef unsigned long DW; typedef void *HANDLE; typedef struct { void *p; } SRW; typedef void (*fn)(const int *);
extern "C" { __declspec(dllimport) HANDLE GetStdHandle(DW); __declspec(dllimport) int WriteFile(HANDLE,const void*,DW,DW*,void*);
__declspec(dllimport) void ExitProcess(unsigned); __declspec(dllimport) const char *GetCommandLineA(void);
__declspec(dllimport) void AcquireSRWLockExclusive(SRW*); __declspec(dllimport) void ReleaseSRWLockExclusive(SRW*); __declspec(dllimport) unsigned char TryAcquireSRWLockExclusive(SRW*);
int __uncaught_exceptions(void); void __CxxFrameHandler4(void); int _fltused = 0;
typedef struct { __declspec(align(16)) unsigned long long Part[2]; } JB; typedef JB jmp_buf[16];
__declspec(noreturn) void longjmp(jmp_buf,int); void *memset(void *d,int c,unsigned long long n){ char volatile *p=(char*)d; while(n--)*p++=c; return d; } }
static char ev[600]; static int en; static SRW lk[64]; static int ids[64], held; extern "C" jmp_buf jb; jmp_buf jb;
static void put(char c){ if (en<590) ev[en++]=c; }
static void num(int v){ char b[12]; int n=0; if (v<0){ put('-'); v=-v; } do b[n++]='0'+v%10; while (v/=10); while (n) put(b[--n]); }
extern "C" void take(int id){ AcquireSRWLockExclusive(&lk[held]); ids[held++]=id; put('+'); num(id); put(' '); }
extern "C" void drop(int id){ put('-'); num(id); if (!held || ids[held-1]!=id) put('!'); else ReleaseSRWLockExclusive(&lk[--held]); put(' '); }
extern "C" void note(int v){ put('n'); num(v); put(' '); }
extern "C" void leave_by_longjmp(void){ longjmp(jb, 9); }
struct Obj { long long pad; int v; Obj(int x); Obj(const Obj &o); ~Obj(); };
Obj::Obj(int x):pad(7),v(x){ put('o'); put('+'); put(' '); } Obj::Obj(const Obj &o):pad(o.pad),v(o.v){ put('o'); put('+'); put(' '); } Obj::~Obj(){ put('o'); put('-'); put(' '); }
#define L(n) extern "C" void n##3(const int*); extern "C" void n##4(const int*);
L(guard) L(guard2) L(catch_int) L(catch_all) L(catch_obj) L(catch_miss) L(rethrow) L(throw_new) L(nested) L(throw_int) L(throw_obj) L(jump)
enum { E_=0, G, G2, CI, CA, CO, CM, RT, TN, NE, TI, TO, JU };
static fn tab[][2]={{0,0},{guard3,guard4},{guard23,guard24},{catch_int3,catch_int4},{catch_all3,catch_all4},{catch_obj3,catch_obj4},{catch_miss3,catch_miss4},{rethrow3,rethrow4},{throw_new3,throw_new4},{nested3,nested4},{throw_int3,throw_int3},{throw_obj3,throw_obj3},{jump3,jump4}};
extern "C" void hop(const int *p){ int s=*p; tab[s>>1][s&1](p+1); }
extern "C" void run_jump(const int *p);   // x.s: _setjmpex with the frame, then hop(p); note(8) when longjmp comes back
struct Sc { const char *name; int j; int s[9]; };
static const Sc sc[]={
 {"catch(int) over a destructor",0,{CI,G,TI,-1}}, {"catch(...) over two destructors",0,{CA,G2,TI,-1}}, {"catch(object by value)",0,{CO,G,TO,-1}},
 {"catch(...) over two frames",0,{CA,G,G2,TI,-1}}, {"catch over a try that does not match",0,{CI,CM,G,TI,-1}}, {"rethrow, caught outside",0,{CI,G,RT,G,TI,-1}},
 {"new throw in a catch block",0,{CI,G,TN,G,TI,-1}}, {"throw and catch inside a catch block",0,{NE,G,TI,0,G,TI,-1}}, {"rethrow inside a catch block",0,{NE,G,TI,0,RT,G,TI,-1}},
 {"longjmp over destructors",1,{G,G2,JU,-1}}, {"longjmp out of a catch block",1,{NE,G,TI,0,G,JU,-1}} };
static void out(const char *s,int n){ DW w; WriteFile(GetStdHandle((DW)-11),s,n,&w,0); }
extern "C" void start(void){
  const char *c=GetCommandLineA(); int first=0,i=0; while (c[i]) i++; while (i && c[i-1]>='0' && c[i-1]<='9') i--; if (i && c[i-1]==' ') while (c[i]) first=first*10+c[i++]-'0';
  int cell=0; if (!first && c==(const char*)1) __CxxFrameHandler4();
  for (const Sc &s : sc) { int pos[9],np=0,n=0; for (;s.s[n]>=0;n++) if (s.s[n]&&s.s[n]!=TI&&s.s[n]!=TO) pos[np++]=n;
    for (int m=0;m<(1<<np);m++,cell++) { if (cell<first) continue;
      int p[10]; for (int k=0;k<n;k++) p[k]=s.s[k]<<1; for (int k=0;k<np;k++) p[pos[k]]|=(m>>k)&1; p[n]=0;
      for (int k=0;k<64;k++) lk[k].p=0; held=0; en=0;
      put('c');put('e');put('l');put('l');put(' ');num(cell);put('|');for(const char*q=s.name;*q;q++)put(*q);put('|');for(int k=0;k<np;k++)put((m>>k)&1?'4':'3');put('|'); out(ev,en); en=0;
      if (s.j) run_jump(p); else hop(p);
      int stuck=0; for (int k=0;k<64;k++) if (!TryAcquireSRWLockExclusive(&lk[k])) stuck++;
      put('|');put('h');num(held);put(' ');put('l');num(stuck);put(' ');put('u');num(__uncaught_exceptions());put('\n'); out(ev,en); } }
  out("END\n",4); ExitProcess(0); }
