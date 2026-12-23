/* frames.dll: functions with a frame register between functions that use rbp for a value */
typedef unsigned long DW; typedef unsigned long long U64; __declspec(dllimport) void RaiseException(DW,DW,DW,const U64*);
__declspec(dllexport) void (*hook)(void);
void use_rbp(int n, volatile int *x, U64 value);  /* rbp.s: keeps value in rbp, as compilers do in functions without a frame register */
__declspec(dllexport) void frame_reg(int n, volatile int *x){ volatile char *b=__builtin_alloca(16+n*8); b[0]=n; if(!n){ U64 a[2]={1,2}; if(hook) hook(); else RaiseException(0xE0001234,0,2,a); } else use_rbp(n,x,0x30098E6B0ull); *x+=b[0]; }

int entry(void*h,DW r,void*x){return 1;}
