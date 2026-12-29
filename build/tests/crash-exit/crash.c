/* crash.exe <case>: ends in an unhandled exception in one particular state. Console only, no window, no display needed.
 * See run.sh for the cases and what to expect. */
#include <windows.h>
#include <winternl.h>
#include <stdio.h>

NTSYSAPI NTSTATUS NTAPI LdrLockLoaderLock( ULONG flags, ULONG *result, ULONG_PTR *magic );
NTSYSAPI void NTAPI RtlAcquirePebLock(void);

static HANDLE go, held;
static volatile LONG ready;

static void say( const char *fmt, ... )
{
    char buf[256]; DWORD n; va_list ap;
    va_start( ap, fmt ); n = wvsprintfA( buf, fmt, ap ); va_end( ap );
    WriteFile( GetStdHandle( STD_OUTPUT_HANDLE ), buf, n, &n, NULL );
}
static __attribute__((noinline)) int deep( int n ) { volatile char b[4000]; b[0] = n; return deep( n + 1 ) + b[0]; }
static __attribute__((noinline)) void boom(void) { *(volatile int *)0x67949a70 = 1; }

static DWORD WINAPI th_crash( void *arg ) { WaitForSingleObject( go, INFINITE ); boom(); return 0; }

/* holds a lock, lets the others go, and crashes "arg" ms later (never when 0) */
static DWORD WINAPI th_heap( void *arg )
{ HeapLock( GetProcessHeap() ); SetEvent( held ); if (!arg) Sleep( INFINITE ); Sleep( (DWORD)(ULONG_PTR)arg ); boom(); return 0; }
static DWORD WINAPI th_loader( void *arg )
{ ULONG r; ULONG_PTR m; LdrLockLoaderLock( 0, &r, &m ); SetEvent( held ); if (!arg) Sleep( INFINITE ); Sleep( (DWORD)(ULONG_PTR)arg ); boom(); return 0; }
static DWORD WINAPI th_peb( void *arg )
{ RtlAcquirePebLock(); SetEvent( held ); if (!arg) Sleep( INFINITE ); Sleep( (DWORD)(ULONG_PTR)arg ); boom(); return 0; }

static void hold( LPTHREAD_START_ROUTINE fn, ULONG_PTR ms )
{ CloseHandle( CreateThread( NULL, 0, fn, (void *)ms, 0, NULL )); WaitForSingleObject( held, INFINITE ); }

/* what a buffer overrun does: everything in the heap's committed blocks after the first one is garbage */
static void ruin_heap(void)
{
    MEMORY_BASIC_INFORMATION mi; void *p[64]; int i; char *start;
    for (i = 0; i < 64; i++) p[i] = HeapAlloc( GetProcessHeap(), 0, 16 + 40 * i );
    for (i = 0; i < 64; i += 2) HeapFree( GetProcessHeap(), 0, p[i] );
    for (start = NULL, i = 0; i < 64; i++) if ((char *)p[i] > start) start = p[i];  /* above everything the loader keeps in the heap */
    VirtualQuery( start, &mi, sizeof(mi) );
    memset( start, 0x67, (char *)mi.BaseAddress + mi.RegionSize - start );
}

/* the same, from the loader's entry of the main module on: exception dispatch reads these entries */
static void ruin_loader(void)
{
    MEMORY_BASIC_INFORMATION mi; char *start = (char *)NtCurrentTeb()->ProcessEnvironmentBlock->Ldr->InMemoryOrderModuleList.Flink;
    VirtualQuery( start, &mi, sizeof(mi) );
    memset( start, 0x67, (char *)mi.BaseAddress + mi.RegionSize - start );
}

static LONG WINAPI flt_exec( EXCEPTION_POINTERS *p )
{ say( "filter: code %08x\r\n", p->ExceptionRecord->ExceptionCode ); return EXCEPTION_EXECUTE_HANDLER; }
static LONG WINAPI flt_search( EXCEPTION_POINTERS *p )
{ say( "filter: code %08x\r\n", p->ExceptionRecord->ExceptionCode ); return EXCEPTION_CONTINUE_SEARCH; }
static LONG WINAPI flt_exit( EXCEPTION_POINTERS *p )
{ void *q = HeapAlloc( GetProcessHeap(), 0, 100 ); say( "filter: code %08x alloc %d\r\n", p->ExceptionRecord->ExceptionCode, q != NULL ); TerminateProcess( GetCurrentProcess(), 42 ); return 0; }
static LONG WINAPI flt_thread( EXCEPTION_POINTERS *p )
{ say( "filter: code %08x\r\n", p->ExceptionRecord->ExceptionCode ); ExitThread( 7 ); return 0; }
static LONG WINAPI flt_boom( EXCEPTION_POINTERS *p )
{ say( "filter: code %08x, crashing\r\n", p->ExceptionRecord->ExceptionCode ); *(volatile int *)0x1234 = 1; return 0; }

/* a debugged child: report what the debugger sees */
static int debug_child( const char *what )
{
    char cmd[300], self[260]; STARTUPINFOA si = { sizeof(si) }; PROCESS_INFORMATION pi; DEBUG_EVENT ev;
    int first = 0, second = 0; DWORD code = 0;
    GetModuleFileNameA( NULL, self, 260 ); wsprintfA( cmd, "\"%s\" %s", self, what );
    if (!CreateProcessA( NULL, cmd, NULL, NULL, FALSE, DEBUG_PROCESS, NULL, NULL, &si, &pi )) return 99;
    while (WaitForDebugEvent( &ev, 20000 ))
    {
        DWORD cont = DBG_CONTINUE;
        if (ev.dwDebugEventCode == EXCEPTION_DEBUG_EVENT &&
            ev.u.Exception.ExceptionRecord.ExceptionCode == STATUS_ACCESS_VIOLATION)
        { if (ev.u.Exception.dwFirstChance) first++; else second++; cont = DBG_EXCEPTION_NOT_HANDLED; }
        else if (ev.dwDebugEventCode == EXIT_PROCESS_DEBUG_EVENT)
        { code = ev.u.ExitProcess.dwExitCode; ContinueDebugEvent( ev.dwProcessId, ev.dwThreadId, cont ); break; }
        ContinueDebugEvent( ev.dwProcessId, ev.dwThreadId, cont );
    }
    say( "debugger: first %d second %d exit %08x\r\n", first, second, code );
    return (first == 1 && second == 1 && code == STATUS_ACCESS_VIOLATION) ? 55 : 98;
}

int main( int argc, char **argv )
{
    const char *c = argc > 1 ? argv[1] : "plain"; int i, n = 5;
    ULONG r; ULONG_PTR m;
    say( "case %s pid %x\r\n", c, GetCurrentProcessId() );
    go = CreateEventA( NULL, TRUE, FALSE, NULL ); held = CreateEventA( NULL, TRUE, FALSE, NULL );
    LoadLibraryA( "user32.dll" );

    if (!strcmp( c, "plain" )) boom();
    if (!strcmp( c, "heap-self" )) { HeapLock( GetProcessHeap() ); boom(); }
    if (!strcmp( c, "heap-ruined" )) { ruin_heap(); HeapAlloc( GetProcessHeap(), 0, 100 ); boom(); }
    if (!strcmp( c, "loader-ruined" )) { ruin_loader(); boom(); }
    if (!strcmp( c, "heap-other-crash" )) { hold( th_heap, 300 ); boom(); }
    if (!strcmp( c, "heap-other-idle" )) { hold( th_heap, 0 ); boom(); }
    if (!strcmp( c, "loader-self" )) { LdrLockLoaderLock( 0, &r, &m ); boom(); }
    if (!strcmp( c, "loader-other-crash" )) { hold( th_loader, 300 ); boom(); }
    if (!strcmp( c, "loader-other-idle" )) { hold( th_loader, 0 ); boom(); }
    if (!strcmp( c, "peb-other-idle" )) { hold( th_peb, 0 ); boom(); }
    if (!strcmp( c, "stack" )) return deep( 1 );
    if (!strcmp( c, "multi" ) || !strcmp( c, "multi-heap" ))
    {
        HANDLE t[5];
        for (i = 0; i < n; i++) t[i] = CreateThread( NULL, 0, th_crash, NULL, 0, NULL );
        Sleep( 200 );
        if (c[5]) HeapLock( GetProcessHeap() );
        SetEvent( go ); if (c[5]) { Sleep( 100 ); boom(); }
        WaitForMultipleObjects( n, t, TRUE, INFINITE );
    }
    if (!strcmp( c, "filter-exec" )) { SetUnhandledExceptionFilter( flt_exec ); boom(); }
    if (!strcmp( c, "filter-search" )) { SetUnhandledExceptionFilter( flt_search ); boom(); }
    if (!strcmp( c, "filter-exit" )) { SetUnhandledExceptionFilter( flt_exit ); boom(); }
    if (!strcmp( c, "filter-exit-heap" )) { SetUnhandledExceptionFilter( flt_exit ); HeapLock( GetProcessHeap() ); boom(); }
    if (!strcmp( c, "filter-boom" )) { SetUnhandledExceptionFilter( flt_boom ); boom(); }
    if (!strcmp( c, "filter-thread" ))
    {
        HANDLE t; DWORD code = 0;
        SetUnhandledExceptionFilter( flt_thread ); SetEvent( go );
        t = CreateThread( NULL, 0, th_crash, NULL, 0, NULL );
        WaitForSingleObject( t, INFINITE ); GetExitCodeThread( t, &code );
        say( "thread code %d\r\n", code ); return code == 7 ? 43 : 97;
    }
    if (!strcmp( c, "errormode" )) { SetErrorMode( SEM_NOGPFAULTERRORBOX ); boom(); }
    if (!strcmp( c, "debugged" )) return debug_child( "plain" );
    if (!strcmp( c, "debugged-heap" )) return debug_child( "heap-self" );
    say( "end of main\r\n" );
    return 0;
}
