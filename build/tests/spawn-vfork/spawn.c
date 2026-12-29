/* spawn.c -- CreateProcess tests for NEUTRON_SPAWN_VFORK.  Build: build.sh.
 *   spawn time MB THREADS N [EXE]     N starts with MB of touched memory while THREADS write to it
 *   spawn stress THREADS N [EXE]      N starts from each thread: arguments, environment, directory, pipes, handle, exit code
 *   spawn misc [EXE]                  suspended, debugged, detached, new console, handle list, long command line, bad files
 *   spawn leak N CHARS                memory of the caller after N starts with a command line of CHARS characters
 *   spawn retry N                     starts every 10 ms while somebody takes the Wine loader away: errors, then right again
 *   spawn suspend N                   another thread suspends the starting thread all the time
 */
#define _WIN32_WINNT 0x0a00
#include <windows.h>
#include <psapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static LARGE_INTEGER freq;
static double now(void) { LARGE_INTEGER t; QueryPerformanceCounter( &t ); return t.QuadPart * 1000.0 / freq.QuadPart; }
static char self[MAX_PATH], other[MAX_PATH];
static volatile LONG stop, failures, checks;
static volatile double *mem; static SIZE_T mem_size; static double worst[64]; static int huge;

#define CHECK(c, ...) do { InterlockedIncrement( &checks ); if (!(c)) { InterlockedIncrement( &failures ); printf( "FAIL %d: ", __LINE__ ); printf( __VA_ARGS__ ); printf( " (error %lu)\n", GetLastError() ); } } while (0)

static DWORD WINAPI toucher( void *arg )
{
    int id = (int)(INT_PTR)arg; SIZE_T i = id * 4096 * 7; double last = now(), t;
    while (!stop)
    {
        int k;
        for (k = 0; k < 64; k++) { SIZE_T o = i % (mem_size ? mem_size : 1); if (mem_size && (huge || (o / 4096) % 128 != 127)) ((volatile char *)mem)[o]++; i += 4096 * 13; }
        t = now(); if (t - last > worst[id]) worst[id] = t - last; last = t;
    }
    return 0;
}

static int child( int argc, char **argv )
{
    char buf[256], cwd[MAX_PATH], in[64] = ""; DWORD n; HANDLE ev;
    if (argc < 3 || !strcmp( argv[2], "exit" )) return argc > 3 ? atoi( argv[3] ) : 0;
    /* child check TOKEN EVENT CODE "quoted arg" */
    GetEnvironmentVariableA( "SPAWN_TOKEN", buf, sizeof(buf) ); GetCurrentDirectoryA( sizeof(cwd), cwd );
    ReadFile( GetStdHandle( STD_INPUT_HANDLE ), in, sizeof(in) - 1, &n, NULL );
    ev = (HANDLE)(ULONG_PTR)strtoul( argv[4], NULL, 0 ); if (!SetEvent( ev )) printf( "NOEVENT " );
    printf( "%s|%s|%s|%s|%s|%d", argv[3], buf, strrchr( cwd, '\\' ) + 1, in, argv[6], argc ); fflush( stdout );
    return atoi( argv[5] );
}

static double start( const char *exe, char *cmd, DWORD flags, PROCESS_INFORMATION *pi )
{
    STARTUPINFOA si = { sizeof(si) }; double t = now();
    if (!CreateProcessA( exe, cmd, NULL, NULL, FALSE, flags, NULL, NULL, &si, pi )) return -1;
    return now() - t;
}

static void do_time( int mb, int threads, int n )
{
    int i; double sum = 0, max = 0, t, w = 0; HANDLE h[64]; PROCESS_INFORMATION pi; char cmd[600];
    mem_size = (SIZE_T)mb << 20;
    if (mb)
    {
        mem = VirtualAlloc( NULL, mem_size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE );
        if (!mem) { printf( "no memory\n" ); exit( 1 ); }
        /* every 128th page read-only: 512 KB mappings, like a big program has, and no 2 MB pages (those have next to no
         * page tables to copy). SPAWN_HUGE=1 leaves the block in one piece. */
        if (!getenv( "SPAWN_HUGE" )) for (SIZE_T k = 127; k < mem_size / 4096; k += 128) { DWORD old; VirtualProtect( (char *)mem + k * 4096, 4096, PAGE_READONLY, &old ); }
        else huge = 1;
        for (SIZE_T k = 0; k < mem_size; k += 4096) if (huge || (k / 4096) % 128 != 127) ((volatile char *)mem)[k] = 1;
    }
    for (i = 0; i < threads; i++) h[i] = CreateThread( NULL, 0, toucher, (void *)(INT_PTR)i, 0, NULL );
    sprintf( cmd, "\"%s\" child exit 7", other );
    for (i = 0; i < 2; i++) { start( other, cmd, 0, &pi ); WaitForSingleObject( pi.hProcess, 30000 ); CloseHandle( pi.hProcess ); CloseHandle( pi.hThread ); }
    Sleep( 300 ); for (i = 0; i < threads; i++) worst[i] = 0;
    Sleep( 500 ); for (w = 0, i = 0; i < threads; i++) if (worst[i] > w) w = worst[i];
    printf( "%d MB, %d threads: idle pause %.1f ms", mb, threads, w );
    for (i = 0; i < threads; i++) worst[i] = 0;
    for (i = 0; i < n; i++)
    {
        DWORD code;
        if ((t = start( other, cmd, 0, &pi )) < 0) { printf( " start failed %lu", GetLastError() ); break; }
        sum += t; if (t > max) max = t;
        if (WaitForSingleObject( pi.hProcess, 30000 ) || !GetExitCodeProcess( pi.hProcess, &code ) || code != 7) printf( " BAD" );
        CloseHandle( pi.hProcess ); CloseHandle( pi.hThread ); Sleep( 50 );
    }
    for (w = 0, i = 0; i < threads; i++) if (worst[i] > w) w = worst[i];
    stop = 1; WaitForMultipleObjects( threads, h, TRUE, 10000 );
    printf( " | CreateProcess avg %.1f max %.1f ms | longest pause %.1f ms\n", sum / n, max, w );
}

static void run_checked( int id, int k )
{
    char cmd[1400], tok[64], dir[MAX_PATH], tmp[MAX_PATH], out[512] = "", expect[512], dname[32], *env, *p; DWORD n, code, got = 0; int want = (id * 31 + k * 7) % 250;
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE }; HANDLE ir, iw, or, ow, ev; STARTUPINFOA si = { sizeof(si) }; PROCESS_INFORMATION pi; const char *e;
    const char *exe = (k & 1) ? other : self;

    sprintf( tok, "t%d-%d", id, k ); GetTempPathA( sizeof(tmp), tmp ); sprintf( dname, "sp%d_%lu", id, GetCurrentProcessId() ); sprintf( dir, "%s%s", tmp, dname ); CreateDirectoryA( dir, NULL );
    ev = CreateEventA( &sa, TRUE, FALSE, NULL ); CreatePipe( &ir, &iw, &sa, 0 ); CreatePipe( &or, &ow, &sa, 0 );
    SetHandleInformation( iw, HANDLE_FLAG_INHERIT, 0 ); SetHandleInformation( or, HANDLE_FLAG_INHERIT, 0 );
    env = malloc( 65536 ); p = env; e = GetEnvironmentStringsA(); while (*e) { size_t l = strlen( e ) + 1; memcpy( p, e, l ); p += l; e += l; }
    p += sprintf( p, "SPAWN_TOKEN=%s", tok ) + 1; *p = 0;
    sprintf( cmd, "\"%s\" child check %s 0x%lx %d \"a b\\\\\\\" c%s\"", exe, tok, (unsigned long)(ULONG_PTR)ev, want, tok );
    si.dwFlags = STARTF_USESTDHANDLES; si.hStdInput = ir; si.hStdOutput = ow; si.hStdError = ow;
    if (!CreateProcessA( exe, cmd, NULL, NULL, TRUE, (k % 3 == 2) ? CREATE_NEW_PROCESS_GROUP : 0, env, dir, &si, &pi )) { CHECK( 0, "CreateProcess %s", tok ); return; }
    CloseHandle( ir ); CloseHandle( ow ); WriteFile( iw, tok, strlen( tok ), &n, NULL ); CloseHandle( iw );
    while (got < sizeof(out) - 1 && ReadFile( or, out + got, sizeof(out) - 1 - got, &n, NULL ) && n) got += n;
    CHECK( !WaitForSingleObject( pi.hProcess, 60000 ), "%s does not end", tok ); GetExitCodeProcess( pi.hProcess, &code );
    sprintf( expect, "%s|%s|%s|%s|a b\\\" c%s|7", tok, tok, dname, tok, tok );
    CHECK( !strcmp( out, expect ), "%s output '%s' not '%s'", tok, out, expect ); CHECK( code == want, "%s code %lu not %d", tok, code, want );
    CHECK( !WaitForSingleObject( ev, 0 ), "%s event", tok );
    CloseHandle( or ); CloseHandle( ev ); CloseHandle( pi.hProcess ); CloseHandle( pi.hThread ); free( env );
}
static int per_thread;
static DWORD WINAPI stresser( void *arg ) { int i; for (i = 0; i < per_thread; i++) run_checked( (int)(INT_PTR)arg, i ); return 0; }

static DWORD code_of( PROCESS_INFORMATION *pi ) { DWORD c = 0xdead; if (WaitForSingleObject( pi->hProcess, 30000 )) c = 0xbad; else GetExitCodeProcess( pi->hProcess, &c ); CloseHandle( pi->hProcess ); CloseHandle( pi->hThread ); return c; }

static void do_misc(void)
{
    char cmd[600], *big; PROCESS_INFORMATION pi; DWORD i, seen = 0; STARTUPINFOEXA six; SIZE_T sz; HANDLE ev, ev2, f; SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE }; DEBUG_EVENT de; char tmp[MAX_PATH];
    static const DWORD fl[] = { 0, DETACHED_PROCESS, CREATE_NEW_CONSOLE, CREATE_NO_WINDOW, CREATE_NEW_PROCESS_GROUP, CREATE_BREAKAWAY_FROM_JOB | CREATE_DEFAULT_ERROR_MODE };
    for (i = 0; i < ARRAYSIZE(fl); i++) { sprintf( cmd, "\"%s\" child exit %lu", other, 20 + i ); CHECK( start( other, cmd, fl[i], &pi ) >= 0 && code_of( &pi ) == 20 + i, "flags %lx", fl[i] ); }
    /* suspended */
    sprintf( cmd, "\"%s\" child exit 33", other ); CHECK( start( other, cmd, CREATE_SUSPENDED, &pi ) >= 0, "suspended" );
    CHECK( WaitForSingleObject( pi.hProcess, 300 ) == WAIT_TIMEOUT, "runs while suspended" ); CHECK( ResumeThread( pi.hThread ) == 1, "resume count" ); CHECK( code_of( &pi ) == 33, "suspended code" );
    /* suspended and killed */
    CHECK( start( other, cmd, CREATE_SUSPENDED, &pi ) >= 0, "suspended 2" ); TerminateProcess( pi.hProcess, 44 ); CHECK( code_of( &pi ) == 44, "terminated code" );
    /* debugger start */
    CHECK( start( other, cmd, DEBUG_ONLY_THIS_PROCESS, &pi ) >= 0, "debug start" );
    while (WaitForDebugEvent( &de, 15000 )) { DWORD c = de.dwDebugEventCode; if (c == CREATE_PROCESS_DEBUG_EVENT) seen |= 1; if (c == LOAD_DLL_DEBUG_EVENT) seen |= 2; if (c == EXCEPTION_DEBUG_EVENT) seen |= 4; ContinueDebugEvent( de.dwProcessId, de.dwThreadId, DBG_CONTINUE ); if (c == EXIT_PROCESS_DEBUG_EVENT) { seen |= 8; break; } }
    CHECK( (seen | 2) == 15, "debug events %lx", seen ); /* a 32-bit debugger gets no DLL events of a 64-bit program */ CHECK( code_of( &pi ) == 33, "debug code" );
    /* handle list: only ev is inherited */
    ev = CreateEventA( &sa, TRUE, FALSE, NULL ); ev2 = CreateEventA( &sa, TRUE, FALSE, NULL ); memset( &six, 0, sizeof(six) ); six.StartupInfo.cb = sizeof(six);
    InitializeProcThreadAttributeList( NULL, 1, 0, &sz ); six.lpAttributeList = malloc( sz ); InitializeProcThreadAttributeList( six.lpAttributeList, 1, 0, &sz ); UpdateProcThreadAttribute( six.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &ev, sizeof(ev), NULL, NULL );
    for (i = 0; i < 2; i++) { sprintf( cmd, "\"%s\" setev 0x%lx", other, (unsigned long)(ULONG_PTR)(i ? ev2 : ev) ); CHECK( CreateProcessA( other, cmd, NULL, NULL, TRUE, EXTENDED_STARTUPINFO_PRESENT, NULL, NULL, &six.StartupInfo, &pi ), "handle list" ); CHECK( code_of( &pi ) == (i ? 0 : 1), "handle list %lu", i ); }
    /* longest command line */
    big = malloc( 32768 ); sprintf( big, "\"%s\" len ", other ); i = strlen( big ); memset( big + i, 'x', 32766 - i ); big[32766] = 0; CHECK( start( other, big, 0, &pi ) >= 0 && code_of( &pi ) == 32766 - i, "long command line" );
    /* bad files: error, and the caller is fine. A cut off program, never a file that is not a PE file at all: Wine
     * hands such a file to the kernel, and binfmt_misc may start the system's own Wine for it. */
    GetTempPathA( sizeof(tmp), tmp ); strcat( tmp, "bad.exe" ); f = CreateFileA( tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL );
    { char head[1024]; HANDLE s = CreateFileA( self, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL ); ReadFile( s, head, sizeof(head), &i, NULL ); CloseHandle( s ); WriteFile( f, head, i, &i, NULL ); } CloseHandle( f );
    strcpy( cmd, "x" ); CHECK( start( tmp, cmd, 0, &pi ) < 0, "cut off exe started" ); CHECK( start( "c:\\nosuch.exe", cmd, 0, &pi ) < 0 && GetLastError() == ERROR_FILE_NOT_FOUND, "missing exe" ); DeleteFileA( tmp );
    /* the caller's own state */
    CHECK( GetFileType( GetStdHandle( STD_OUTPUT_HANDLE ) ) != FILE_TYPE_UNKNOWN, "own stdout" );
}

static SIZE_T priv(void) { PROCESS_MEMORY_COUNTERS_EX c = { sizeof(c) }; GetProcessMemoryInfo( GetCurrentProcess(), (void *)&c, sizeof(c) ); return c.PagefileUsage; /* RssAnon + VmSwap; Wine leaves PrivateUsage empty */ }
static void do_leak( int n, int chars )
{
    char *cmd = malloc( chars + 600 ); PROCESS_INFORMATION pi; int i, k; SIZE_T a = 0;
    for (i = 0; i < n + 5; i++)
    {
        sprintf( cmd, "\"%s\" child exit 0 ", other ); k = strlen( cmd ); if (chars > k) { memset( cmd + k, 'y', chars - k ); cmd[chars] = 0; }
        if (i == 5) a = priv();
        if (start( other, cmd, 0, &pi ) < 0) { printf( "start failed %lu\n", GetLastError() ); return; }
        code_of( &pi );
    }
    printf( "%d starts, command line %d: caller grew by %.1f KB per start\n", n, chars, ((double)priv() - a) / 1024 / n );
}

static void do_retry( int n )
{
    char cmd[600]; PROCESS_INFORMATION pi; int i, ok = 0, fail = 0, last = 0; DWORD err = 0; SIZE_T a = priv();
    for (i = 0; i < n; i++) { sprintf( cmd, "\"%s\" child exit 5", other ); if (start( other, cmd, 0, &pi ) < 0) { fail++; err = GetLastError(); last = 0; } else if (code_of( &pi ) == 5) { ok++; last = 1; } Sleep( 10 ); }
    printf( "retry: %d right, %d failed (error %lu), right at the end %d, caller grew %.0f KB\n", ok, fail, err, last, ((double)priv() - a) / 1024 );
}

static HANDLE main_thread; static volatile LONG suspends;
static DWORD WINAPI suspender( void *arg ) { CONTEXT c; while (!stop) { if (SuspendThread( main_thread ) != ~0u) { c.ContextFlags = CONTEXT_FULL; GetThreadContext( main_thread, &c ); ResumeThread( main_thread ); suspends++; } if (!(suspends % 8)) Sleep( 1 ); } return 0; }
static void do_suspend( int n )
{
    char cmd[600]; PROCESS_INFORMATION pi; int i, ok = 0; HANDLE h; double t = now();
    DuplicateHandle( GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &main_thread, 0, FALSE, DUPLICATE_SAME_ACCESS ); h = CreateThread( NULL, 0, suspender, NULL, 0, NULL );
    for (i = 0; i < n; i++) { sprintf( cmd, "\"%s\" child exit %d", other, i % 200 ); if (start( other, cmd, 0, &pi ) >= 0 && code_of( &pi ) == i % 200) ok++; }
    stop = 1; WaitForSingleObject( h, 5000 ); CHECK( ok == n, "suspend: %d of %d", ok, n ); printf( "suspend: %d of %d right, %ld suspends, %.0f ms\n", ok, n, suspends, now() - t );
}

int main( int argc, char **argv )
{
    int i, n; HANDLE h[64]; const char *o = NULL;
    QueryPerformanceFrequency( &freq );
    if (argc > 1 && !strcmp( argv[1], "child" )) return child( argc, argv );
    if (argc > 2 && !strcmp( argv[1], "setev" )) return SetEvent( (HANDLE)(ULONG_PTR)strtoul( argv[2], NULL, 0 ) );
    if (argc > 2 && !strcmp( argv[1], "len" )) return strlen( argv[2] );
    if (argc < 2) return 1;
    setvbuf( stdout, NULL, _IONBF, 0 ); SetErrorMode( SEM_FAILCRITICALERRORS ); GetModuleFileNameA( NULL, self, sizeof(self) );
    if (!strcmp( argv[1], "time" )) o = argc > 5 ? argv[5] : NULL; else if (!strcmp( argv[1], "stress" )) o = argc > 4 ? argv[4] : NULL; else if (!strcmp( argv[1], "misc" )) o = argc > 2 ? argv[2] : NULL;
    if (o) GetFullPathNameA( o, sizeof(other), other, NULL ); else strcpy( other, self );
    if (!strcmp( argv[1], "time" )) { do_time( atoi( argv[2] ), atoi( argv[3] ), atoi( argv[4] ) ); return 0; }
    if (!strcmp( argv[1], "stress" )) { n = atoi( argv[2] ); per_thread = atoi( argv[3] ); for (i = 0; i < n; i++) h[i] = CreateThread( NULL, 0, stresser, (void *)(INT_PTR)i, 0, NULL ); WaitForMultipleObjects( n, h, TRUE, INFINITE ); }
    if (!strcmp( argv[1], "misc" )) do_misc();
    if (!strcmp( argv[1], "leak" )) { do_leak( atoi( argv[2] ), atoi( argv[3] ) ); return 0; }
    if (!strcmp( argv[1], "retry" )) { do_retry( atoi( argv[2] ) ); return 0; }
    if (!strcmp( argv[1], "suspend" )) do_suspend( atoi( argv[2] ) );
    printf( "%s: %ld checks, %ld failures\n", argv[1], checks, failures ); return failures != 0;
}
