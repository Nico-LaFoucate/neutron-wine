/* A driver library gave this thread another signal stack (driver.c). Wine must still know which thread a signal is for.
 *   suspend   other thread suspends this one 200 times
 *   message   the same while this one waits in GetMessage()
 *   fault     access violations, caught by a handler
 *   hang      this one holds a critical section for 8 s: the hang report suspends all threads (NEUTRON_HANG_REPORT=0: it does not)
 *   syscall   a system call without ntdll.dll (some programs do that), which comes to Wine as a signal too
 *   other     access violations in a thread that never called the driver
 *   traps     int3, single steps and a hardware breakpoint, caught by a handler
 *   stack     a guard page, 800 KB of stack that grow, and a stack overflow, caught by a handler
 *   end       a thread that called the driver has faults and ends; a new one takes its place
 *   kill      a thread that called the driver is ended from outside with TerminateThread()
 *   pipe      data comes for an overlapped read while this one waits: the server sends a signal for it (system APC)
 *   poll      the same, but this one is busy when the data comes, and looks for it again and again; another thread has faults
 *   remote    another process allocates memory in this one while it waits (system APC too) and then ends it
 *   worker    a thread of the driver writes to a page without access: the program has to end, not to hang */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifdef __i386__
#define BAIT ((volatile unsigned char *)0xa0000000)
#define Rax Eax
#define Rip Eip
#define Rsp Esp
#define AX "eax"
#else
#define BAIT ((volatile unsigned char *)0x100000000000)
#define AX "rax"
#endif
static volatile LONG stop, caught;
static HANDLE main_thread;
static int verbose;
static DWORD WINAPI suspender( void *arg )
{
    int i, ok = 0;
    for (i = 0; i < 200; i++)
    {
        CONTEXT ctx; ctx.ContextFlags = CONTEXT_CONTROL;
        if (SuspendThread( main_thread ) != ~0u && GetThreadContext( main_thread, &ctx ) && ctx.Rip) ok++;
        ResumeThread( main_thread );
    }
    stop = 1;
    PostThreadMessageA( GetThreadId( main_thread ), WM_QUIT, 0, 0 );
    return ok;
}
static LONG CALLBACK handler( EXCEPTION_POINTERS *ptr )
{
    if (ptr->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    caught++;
    if (verbose) { printf( "  exception %ld at %p address %p\n", caught, ptr->ExceptionRecord->ExceptionAddress, (void *)ptr->ExceptionRecord->ExceptionInformation[1] ); fflush( stdout ); }
    ptr->ContextRecord->Rax = (DWORD_PTR)&caught;  /* the read below goes through rax */
    return EXCEPTION_CONTINUE_EXECUTION;
}
static DWORD WINAPI faults( void *arg )
{
    int i;
    for (i = 0; i < 20; i++) { DWORD_PTR a = 8; __asm__ volatile( "movl (%%" AX "),%%ecx" : "+a"(a) :: "ecx", "memory" ); }
    return 0;
}

/* traps: addresses are checked too, a trap that comes at an address in a library is no trap of the program */
extern char int3_at[] __asm__( "int3_at" ), step_at[] __asm__( "step_at" ), step_end[] __asm__( "step_end" ), hw_at[] __asm__( "hw_at" );
static volatile LONG breaks, steps, hws, wrong;
static LONG CALLBACK trap_handler( EXCEPTION_POINTERS *ptr )
{
    DWORD code = ptr->ExceptionRecord->ExceptionCode;
    char *ip = (char *)ptr->ContextRecord->Rip;
    if (code != EXCEPTION_BREAKPOINT && code != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    if (verbose) { printf( "  exception %#lx at %p\n", code, ip ); fflush( stdout ); }
    if (code == EXCEPTION_BREAKPOINT && ip == int3_at) { breaks++; ptr->ContextRecord->Rip++; }
    else if (code == EXCEPTION_SINGLE_STEP && ip == hw_at) { hws++; ptr->ContextRecord->Dr7 = 0; }
    else if (code == EXCEPTION_SINGLE_STEP && ip > step_at && ip <= step_end) steps++;
    else wrong++;
    return EXCEPTION_CONTINUE_EXECUTION;
}
static __attribute__((noinline)) void do_int3(void) { __asm__ volatile( ".globl int3_at\nint3_at: int3\n\tnop" ); }
static __attribute__((noinline)) void do_step(void)
{
#ifdef __i386__
    __asm__ volatile( "pushfl\n\torl $0x100,(%%esp)\n\tpopfl\n.globl step_at\nstep_at: nop\n\t.globl step_end\nstep_end: nop" ::: "cc", "memory" );
#else
    __asm__ volatile( "leaq -128(%%rsp),%%rsp\n\tpushfq\n\torl $0x100,(%%rsp)\n\tpopfq\n.globl step_at\nstep_at: nop\n\t.globl step_end\nstep_end: nop\n\tleaq 128(%%rsp),%%rsp" ::: "cc", "memory" );
#endif
}
static __attribute__((noinline)) void do_hw(void) { __asm__ volatile( ".globl hw_at\nhw_at: nop" ); }

/* stack */
static void *back[5];
static volatile LONG guards, overflows;
static char *volatile guard_page;
static LONG CALLBACK stack_handler( EXCEPTION_POINTERS *ptr )
{
    DWORD code = ptr->ExceptionRecord->ExceptionCode;
    if (code == STATUS_GUARD_PAGE_VIOLATION && (char *)ptr->ExceptionRecord->ExceptionInformation[1] == guard_page) { guards++; return EXCEPTION_CONTINUE_EXECUTION; }
    if (code == EXCEPTION_STACK_OVERFLOW) { overflows++; __builtin_longjmp( back, 1 ); }
    return EXCEPTION_CONTINUE_SEARCH;
}
static __attribute__((noinline)) int deep( int n )
{
    volatile char room[3000];
    room[0] = n;
    return n ? deep( n - 1 ) + room[0] * 0 + 1 : 0;
}

static int (WINAPI *platforms)( UINT, void *, UINT * );
static volatile LONG called;
static DWORD WINAPI driver_thread( void *arg )
{
    UINT n = 0;
    platforms( 0, NULL, &n );
    if (arg) { volatile unsigned spin = 0; called = 1; for (;;) spin++; }
    faults( NULL );
    called = 1;
    return 42;
}
static CRITICAL_SECTION cs;
static DWORD WINAPI waiter( void *arg ) { EnterCriticalSection( &cs ); LeaveCriticalSection( &cs ); return 0; }
static int report( const char *what, int ok )
{
    int byte = BAIT[0x340], good = ok && byte == 0x28;
    printf( "%s %s: %s, stale memory +0x340 is %#x (expected 0x28)\n", good ? "ok  " : "FAIL", what, ok ? "done" : "NOT done", byte );
    fflush( stdout );
    return !good;
}
int main( int argc, char **argv )
{
    const char *mode = argc > 1 ? argv[1] : "suspend";
    UINT n = 0; DWORD ok = 0; int i;
    verbose = argc > 2;
    platforms = (void *)GetProcAddress( LoadLibraryA( "opencl.dll" ), "clGetPlatformIDs" );
    if (!platforms) { printf( "no opencl.dll\n" ); return 2; }
    if (!strcmp( mode, "end" ) || !strcmp( mode, "kill" ))
    {
        HANDLE t; DWORD code = 0;
        AddVectoredExceptionHandler( 1, handler );
        t = CreateThread( NULL, 0, driver_thread, mode[0] == 'k' ? &n : NULL, 0, NULL );
        if (mode[0] == 'k')
        {
            for (i = 0; i < 500 && !called; i++) Sleep( 10 );
            TerminateThread( t, 42 );
            caught = 20;
        }
        ok = !WaitForSingleObject( t, 5000 ) && GetExitCodeThread( t, &code ) && code == 42 && caught == 20;
        for (i = 0; ok && i < 10; i++)
        {
            CloseHandle( t ); caught = 0;
            t = CreateThread( NULL, 0, faults, NULL, 0, NULL );
            ok = !WaitForSingleObject( t, 5000 ) && caught == 20;
        }
        return report( mode, ok );
    }
    if (!strcmp( mode, "remote" ))
    {
        char cmd[300]; STARTUPINFOA si = { sizeof(si) }; PROCESS_INFORMATION pi; HANDLE ready = CreateEventA( NULL, TRUE, FALSE, "signal-stack-ready" );
        ULONGLONG start; void *mem; DWORD code = 0;
        sprintf( cmd, "\"%s\" wait", argv[0] );
        if (!CreateProcessA( NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi )) { printf( "FAIL no child\n" ); return 1; }
        if (WaitForSingleObject( ready, 10000 )) { printf( "FAIL child not ready\n" ); return 1; }
        Sleep( 300 ); start = GetTickCount64();
        for (i = 0; i < 20; i++) if ((mem = VirtualAllocEx( pi.hProcess, NULL, 0x1000, MEM_COMMIT, PAGE_READWRITE )) && VirtualFreeEx( pi.hProcess, mem, 0, MEM_RELEASE )) ok++;
        ok = ok == 20 && GetTickCount64() - start < 3000 && TerminateProcess( pi.hProcess, 42 ) && !WaitForSingleObject( pi.hProcess, 5000 ) && GetExitCodeProcess( pi.hProcess, &code ) && code == 42;
        printf( "%s remote: %s\n", ok ? "ok  " : "FAIL", ok ? "done" : "NOT done" ); fflush( stdout );
        return !ok;
    }
    platforms( 0, NULL, &n );
    if (!strcmp( mode, "wait" ))
    {
        SetEvent( OpenEventA( EVENT_MODIFY_STATE, FALSE, "signal-stack-ready" ));
        WaitForSingleObject( CreateEventA( NULL, TRUE, FALSE, NULL ), 30000 );
        return 1;
    }
    if (IsBadReadPtr( (void *)BAIT, 1 )) { printf( "driver not loaded\n" ); return 2; }
    if (!strcmp( mode, "suspend" ) || !strcmp( mode, "message" ))
    {
        HANDLE t; volatile unsigned spin = 0; MSG msg;
        PeekMessageA( &msg, 0, 0, 0, PM_NOREMOVE );
        DuplicateHandle( GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &main_thread, 0, FALSE, DUPLICATE_SAME_ACCESS );
        t = CreateThread( NULL, 0, suspender, NULL, 0, NULL );
        if (mode[0] == 'm') while (GetMessageA( &msg, 0, 0, 0 ) > 0) ;
        else while (!stop) spin++;
        WaitForSingleObject( t, 5000 ); GetExitCodeThread( t, &ok );
        return report( mode, ok == 200 );
    }
    if (!strcmp( mode, "hang" ))
    {
        HANDLE t; volatile unsigned spin = 0; ULONGLONG start = GetTickCount64();
        InitializeCriticalSection( &cs ); EnterCriticalSection( &cs );
        t = CreateThread( NULL, 0, waiter, NULL, 0, NULL );
        while (GetTickCount64() - start < 8000) spin++;
        LeaveCriticalSection( &cs );
        return report( "hang", !WaitForSingleObject( t, 5000 ) );
    }
    if (!strcmp( mode, "traps" ))
    {
        CONTEXT ctx = { .ContextFlags = CONTEXT_DEBUG_REGISTERS };
        AddVectoredExceptionHandler( 1, trap_handler );
        for (i = 0; i < 5; i++)
        {
            /* the first one that LLVM sees is a different one each time; TEST_TRAP picks it */
            int first = getenv( "TEST_TRAP" ) ? atoi( getenv( "TEST_TRAP" )) : 0, k;
            for (k = 0; k < 3; k++) switch ((first + k) % 3)
            {
            case 0: do_int3(); break;
            case 1: do_step(); break;
            case 2: ctx.Dr0 = (DWORD_PTR)hw_at; ctx.Dr7 = 1; SetThreadContext( GetCurrentThread(), &ctx ); do_hw(); break;
            }
        }
        if (breaks != 5 || steps < 5 || hws != 5 || wrong) printf( "  int3 %ld (5) steps %ld (5+) hardware %ld (5) at a wrong address %ld (0)\n", breaks, steps, hws, wrong );
        return report( mode, breaks == 5 && steps >= 5 && hws == 5 && !wrong );
    }
    if (!strcmp( mode, "stack" ))
    {
        int grown;
        AddVectoredExceptionHandler( 1, stack_handler );
        guard_page = VirtualAlloc( NULL, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE | PAGE_GUARD );
        for (i = 0; i < 5; i++) { DWORD old; *(volatile char *)guard_page; VirtualProtect( guard_page, 0x1000, PAGE_READWRITE | PAGE_GUARD, &old ); }
        grown = deep( 270 );
        if (!__builtin_setjmp( back )) deep( 100000 );
        if (guards != 5 || grown != 270 || overflows != 1) printf( "  guard page %ld (5) grown %d (270) overflow %ld (1)\n", guards, grown, overflows );
        return report( mode, guards == 5 && grown == 270 && overflows == 1 );
    }
    if (!strcmp( mode, "pipe" ) || !strcmp( mode, "poll" ))
    {
        HANDLE in, out; OVERLAPPED ov = { 0 }; char buffer[16]; DWORD done; extern DWORD WINAPI writer( void * );
        in = CreateNamedPipeA( "\\\\.\\pipe\\signal-stack", PIPE_ACCESS_INBOUND | FILE_FLAG_OVERLAPPED, PIPE_TYPE_BYTE, 1, 4096, 4096, 0, NULL );
        out = CreateFileA( "\\\\.\\pipe\\signal-stack", GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL );
        ov.hEvent = CreateEventA( NULL, TRUE, FALSE, NULL );
        if (!strcmp( mode, "poll" ))
        {
            ULONGLONG start = GetTickCount64(); volatile unsigned spin = 0;
            AddVectoredExceptionHandler( 1, handler );
            ReadFile( in, buffer, 1, NULL, &ov );
            CreateThread( NULL, 0, writer, out, 0, NULL );
            while (GetTickCount64() - start < 100) spin++;
            CreateThread( NULL, 0, faults, NULL, 0, NULL );
            for (i = 0; i < 100; i++) if (!WaitForSingleObject( ov.hEvent, 20 )) break;
            return report( mode, i < 100 );
        }
        CreateThread( NULL, 0, writer, out, 0, NULL );
        for (i = 0; i < 20; i++)
        {
            ResetEvent( ov.hEvent );
            if (!ReadFile( in, buffer, 1, NULL, &ov ) && GetLastError() != ERROR_IO_PENDING) break;
            if (WaitForSingleObject( ov.hEvent, 3000 )) { printf( "  read %d: no answer in 3 s\n", i ); break; }
            if (GetOverlappedResult( in, &ov, &done, FALSE ) && done == 1) ok++;
        }
        return report( mode, ok == 20 );
    }
#ifdef __x86_64__
    if (!strcmp( mode, "syscall" ))
    {
        const unsigned char *stub = (void *)GetProcAddress( GetModuleHandleA( "ntdll.dll" ), "NtQueryPerformanceCounter" );
        for (i = 0; i < 5; i++)
        {
            LARGE_INTEGER count = {{0}}; DWORD64 ret = *(const DWORD *)(stub + 4);  /* mov r10,rcx; mov eax,number */
            register void *arg __asm__( "r10" ) = &count; register DWORD64 arg2 __asm__( "rdx" ) = 0;
            __asm__ volatile( "syscall" : "+a"(ret), "+r"(arg), "+r"(arg2) :: "rcx", "r8", "r9", "r11", "memory" );
            if (verbose) { printf( "  status %#llx counter %#llx\n", ret, count.QuadPart ); fflush( stdout ); }
            if (!ret && count.QuadPart) ok++;
        }
        return report( mode, ok == 5 );
    }
#endif
    if (!strcmp( mode, "fault" ) || !strcmp( mode, "other" ))
    {
        AddVectoredExceptionHandler( 1, handler );
        if (mode[0] == 'f') faults( NULL );
        else WaitForSingleObject( CreateThread( NULL, 0, faults, NULL, 0, NULL ), 5000 );
        return report( mode, caught == 20 );
    }
    else
    {
        volatile char *p = VirtualAlloc( NULL, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_NOACCESS );
        *(volatile char *volatile *)(BAIT + 0x800) = p;
        for (i = 0; i < 300 && !*(volatile int *)(BAIT + 0x808); i++) Sleep( 10 );
        return report( "worker (the program should have ended)", 0 );
    }
}
DWORD WINAPI writer( void *out )
{
    DWORD done; int i;
    for (i = 0; i < 20; i++) { Sleep( 20 ); WriteFile( out, "x", 1, &done, NULL ); }
    return 0;
}
