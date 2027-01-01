/* A driver library gave this thread another signal stack (driver.c). Wine must still know which thread a signal is for.
 *   suspend   other thread suspends this one 200 times
 *   message   the same while this one waits in GetMessage()
 *   fault     access violations, caught by a handler
 *   hang      this one holds a critical section for 8 s: the hang report suspends all threads (NEUTRON_HANG_REPORT=0: it does not)
 *   syscall   a system call without ntdll.dll (some programs do that), which comes to Wine as a signal too
 *   other     access violations in a thread that never called the driver
 *   worker    a thread of the driver writes to a page without access: the program has to end, not to hang */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#define BAIT ((volatile unsigned char *)0x100000000000)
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
    ptr->ContextRecord->Rax = (DWORD64)&caught;  /* the read below goes through rax */
    return EXCEPTION_CONTINUE_EXECUTION;
}
static DWORD WINAPI faults( void *arg )
{
    int i;
    for (i = 0; i < 20; i++) { DWORD64 a = 8; __asm__ volatile( "movl (%%rax),%%ecx" : "+a"(a) :: "rcx", "memory" ); }
    return 0;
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
    int (WINAPI *platforms)( UINT, void *, UINT * ) = (void *)GetProcAddress( LoadLibraryA( "opencl.dll" ), "clGetPlatformIDs" );
    const char *mode = argc > 1 ? argv[1] : "suspend";
    UINT n = 0; DWORD ok = 0; int i;
    verbose = argc > 2;
    if (!platforms) { printf( "no opencl.dll\n" ); return 2; }
    platforms( 0, NULL, &n );
    if (VirtualQuery( (void *)BAIT, &(MEMORY_BASIC_INFORMATION){0}, sizeof(MEMORY_BASIC_INFORMATION) ) && IsBadReadPtr( (void *)BAIT, 1 )) { printf( "driver not loaded\n" ); return 2; }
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
