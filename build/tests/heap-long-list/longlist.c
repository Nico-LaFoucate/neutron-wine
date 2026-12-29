/* longlist.c -- long free lists in the Windows heap, for NEUTRON_HEAP_FREE_WALK.  Build: build.sh.
 *   longlist walk FREE [SERIAL]        time of an allocation with FREE free blocks in its list that are a little too small
 *   longlist spin FREE SECONDS          the same all the time, for a profiler
 *   longlist second                    the only fitting block is behind the first rejected ones: it must be found
 *   longlist fixed                     a heap that cannot grow, nearly full: what still fits
 *   longlist rand OPS SEED LIVE [THREADS] [MIX]  random work with content checks, HeapValidate, HeapWalk; peak and final memory
 *                                      MIX 0 all sizes, 1 with large blocks, 2 one size class, 3 mostly one size class
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static LARGE_INTEGER freq;
static double now(void) { LARGE_INTEGER t; QueryPerformanceCounter( &t ); return t.QuadPart * 1e6 / freq.QuadPart; }

/* All above 32 KB, where nothing goes to the low fragmentation front end: small separators would live in its groups,
 * and the freed blocks would merge. SMALL and WANT belong to the same free list (0xa000-0xbff0). */
#define SEP   0x8100
#define SMALL 0xa100
#define WANT  0xbf00
static int cmp( const void *a, const void *b ) { double x = *(double *)a, y = *(double *)b; return x < y ? -1 : x > y; }

static void do_walk( int count, DWORD hflags, int secs )
{
    HANDLE heap = HeapCreate( hflags, 0, 0 ); void **p = malloc( count * 2 * sizeof(*p) + 1 ), *q[400]; double t[400], sum = 0; int i;
    for (i = 0; i < count * 2; i++) p[i] = HeapAlloc( heap, 0, (i & 1) ? SEP : SMALL );
    for (i = 0; i < count * 2; i += 2) HeapFree( heap, 0, p[i] );          /* COUNT free blocks, kept apart by the small ones */
    for (i = 0; i < 400; i++) { double a = now(); q[i] = HeapAlloc( heap, 0, WANT ); t[i] = now() - a; sum += t[i]; if (!q[i]) { printf( "no memory\n" ); return; } }
    if (secs) { double e = now() + secs * 1e6; int n = 0; while (now() < e) { for (i = 0; i < 400; i++) HeapFree( heap, 0, q[i] ); for (i = 0; i < 400; i++) q[i] = HeapAlloc( heap, 0, WANT ); n++; } printf( "%d rounds of 400\n", n ); }
    qsort( t, 400, sizeof(*t), cmp );
    printf( "%d too small free blocks: median %.2f us, average %.2f us, valid %d\n", count, t[200], sum / 400, HeapValidate( heap, 0, NULL ) );
    HeapDestroy( heap );
}

static int do_second(void)
{
    int round, found = 0;
    for (round = 0; round < 200; round++)
    {
        /* fixed size heap, filled up; free 40 + ROUND too small blocks and one that fits, freed first = last in the list */
        HANDLE heap = HeapCreate( 0, 0x10000, 0x1000000 ); void *p[1200], *fit, *r; int i, n = 0, small = 40 + round % 60;
        fit = HeapAlloc( heap, 0, 0xbf80 ); HeapAlloc( heap, 0, SEP );
        for (i = 0; i < small; i++) { p[n++] = HeapAlloc( heap, 0, SMALL ); HeapAlloc( heap, 0, SEP ); }
        while (HeapAlloc( heap, 0, 0x7fff0 )) {} while (HeapAlloc( heap, 0, 0x9000 )) {} while (HeapAlloc( heap, 0, 0x1000 )) {} while (HeapAlloc( heap, 0, 0x100 )) {}
        HeapFree( heap, 0, fit ); for (i = 0; i < small; i++) HeapFree( heap, 0, p[i] );
        r = HeapAlloc( heap, 0, WANT ); if (r && r == fit) found++; if (!HeapValidate( heap, 0, NULL )) printf( "INVALID\n" );
        HeapDestroy( heap );
    }
    printf( "second pass: the only fitting block found %d of 200\n", found ); return found != 200;
}

static void do_fixed(void)
{
    /* a heap of 16 MB that cannot grow: random work until the first failure, then how large a block still fits */
    int seed; double ops = 0, big = 0;
    for (seed = 1; seed <= 40; seed++)
    {
        HANDLE heap = HeapCreate( 0, 0x10000, 0x1000000 ); static void *p[2000]; unsigned x = seed * 7919; int i, n = 0; SIZE_T s;
        memset( p, 0, sizeof(p) );
        for (i = 0; i < 200000; i++)
        {
            unsigned k; x = x * 1103515245 + 12345; k = (x >> 8) % 215; if (p[k]) { HeapFree( heap, 0, p[k] ); p[k] = NULL; }
            x = x * 1103515245 + 12345; s = 0x8100 + (x >> 8) % 0x7000; if (n++ >= 0 && !((x >> 5) % 13)) s *= 5; if (!(p[k] = HeapAlloc( heap, 0, s ))) break;
        }
        ops += i; for (s = 0x70000; s > 0x100; s -= 0x100) { void *r = HeapAlloc( heap, 0, s ); if (r) break; } big += s; HeapDestroy( heap );
    }
    printf( "fixed 16 MB heap, 40 seeds: average %.0f allocations until the first failure, largest block left %.0f KB\n", ops / 40, big / 40 / 1024 );
}

struct slot { unsigned char *p; unsigned size, tag; };
static HANDLE rheap; static int ops, live, stream; static volatile LONG bad; static volatile LONGLONG used, peak_used; static SIZE_T peak_commit;
static SIZE_T committed( SIZE_T *reserved )
{
    MEMORY_BASIC_INFORMATION m; char *a = NULL; SIZE_T c = 0, r = 0; PROCESS_HEAP_ENTRY e; (void)a; (void)m;
    e.lpData = NULL; HeapLock( rheap ); while (HeapWalk( rheap, &e )) { if (e.wFlags & PROCESS_HEAP_REGION) { c += e.Region.dwCommittedSize; r += e.Region.dwUnCommittedSize; } else if ((e.wFlags & PROCESS_HEAP_ENTRY_BUSY) && e.cbData >= 0x7f000 * (sizeof(void *) / 4)) c += e.cbData; }
    if (GetLastError() != ERROR_NO_MORE_ITEMS) { bad++; printf( "HeapWalk error %lu\n", GetLastError() ); }
    HeapUnlock( rheap ); if (reserved) *reserved = c + r; return c;
}
static void fill( struct slot *s ) { unsigned i; memset( s->p, (unsigned char)s->tag, s->size < 64 ? s->size : 64 ); if (s->size > 128) memset( s->p + s->size - 64, (unsigned char)~s->tag, 64 ); for (i = 4096; i + 68 < s->size; i += 4096) *(unsigned *)(s->p + (i & ~3)) = s->tag; }
static int good( struct slot *s ) { unsigned i; for (i = 0; i < 64 && i < s->size; i++) if (s->p[i] != (unsigned char)s->tag && !(s->size > 128 && i >= s->size - 64)) return 0; if (s->size > 128) for (i = s->size - 64; i < s->size; i++) if (s->p[i] != (unsigned char)~s->tag) return 0; for (i = 4096; i + 68 < s->size; i += 4096) if (*(unsigned *)(s->p + (i & ~3)) != s->tag) return 0; return 1; }
static unsigned pick( unsigned *x )
{
    unsigned r; *x = *x * 1664525 + 1013904223; r = *x >> 7;
    if (stream == 2) return 0xa000 + (r >> 3) % 0x1f00;              /* one free list only: worst case for a bounded walk */
    if (stream == 3) return (r & 7) ? 0xa000 + (r >> 3) % 0x1f00 : 0x8100 + (r >> 3) % 0x20000;
    switch (r % 16) { case 0: case 1: case 2: case 3: case 4: case 5: return 1 + (r >> 4) % 0x400; case 6: case 7: case 8: case 9: return 0x400 + (r >> 4) % 0x7000; case 10: case 11: case 12: case 13: return 0x8000 + (r >> 4) % 0x18000; case 14: return 0x20000 + (r >> 4) % 0x50000; default: return stream ? 0x40000 + (r >> 4) % 0xc0000 : 0x8000 + (r >> 4) % 0x4000; }
}
static DWORD WINAPI worker( void *arg )
{
    unsigned x = (unsigned)(ULONG_PTR)arg * 2654435 + 17; int i; struct slot *s = calloc( live, sizeof(*s) );
    for (i = 0; i < ops; i++)
    {
        struct slot *t; unsigned n; x = x * 1664525 + 1013904223; t = &s[(x >> 9) % live];
        if (t->p && !good( t )) { bad++; printf( "CONTENT %p size %u\n", t->p, t->size ); }
        n = pick( &x );
        if (t->p && !((x >> 11) % 8)) { unsigned char *q = HeapReAlloc( rheap, 0, t->p, n ); if (!q) { printf( "realloc %u failed\n", n ); bad++; } else { InterlockedExchangeAdd64( &used, (LONGLONG)n - t->size ); t->p = q; t->size = n; t->tag = i * 7 + 1; fill( t ); } }
        else if (t->p) { HeapFree( rheap, 0, t->p ); InterlockedExchangeAdd64( &used, -(LONGLONG)t->size ); t->p = NULL; }
        else { t->p = HeapAlloc( rheap, 0, n ); if (!t->p) { printf( "alloc %u failed\n", n ); bad++; } else { t->size = n; t->tag = i * 7 + 1; fill( t ); InterlockedExchangeAdd64( &used, n ); } }
        if (used > peak_used) peak_used = used;
        if (!(i % (ops / 50 + 1))) { SIZE_T c = committed( NULL ); if (c > peak_commit) peak_commit = c; }
        if (!(i % (ops / 8 + 1)) && !HeapValidate( rheap, 0, NULL )) { bad++; printf( "HeapValidate failed at %d\n", i ); }
    }
    for (i = 0; i < live; i++) if (s[i].p && !good( &s[i] )) { bad++; printf( "CONTENT at the end\n" ); }
    return 0;
}

int main( int argc, char **argv )
{
    HANDLE h[64]; int i, n; double t; SIZE_T c, r; 
    QueryPerformanceFrequency( &freq ); setvbuf( stdout, NULL, _IONBF, 0 ); if (argc < 2) return 1;
    if (!strcmp( argv[1], "walk" )) { do_walk( atoi( argv[2] ), argc > 3 ? HEAP_NO_SERIALIZE : 0, 0 ); return 0; }
    if (!strcmp( argv[1], "spin" )) { do_walk( atoi( argv[2] ), 0, atoi( argv[3] ) ); return 0; }
    if (!strcmp( argv[1], "second" )) return do_second();
    if (!strcmp( argv[1], "fixed" )) { do_fixed(); return 0; }
    ops = atoi( argv[2] ); live = atoi( argv[4] ); n = argc > 5 ? atoi( argv[5] ) : 1; stream = argc > 6 ? atoi( argv[6] ) : 0; rheap = HeapCreate( 0, 0, 0 ); t = now();
    for (i = 0; i < n; i++) h[i] = CreateThread( NULL, 0, worker, (void *)(ULONG_PTR)(atoi( argv[3] ) + i * 101), 0, NULL ); WaitForMultipleObjects( n, h, TRUE, INFINITE );
    t = now() - t; c = committed( &r );
    printf( "seed %s: %d x %d ops, live %d: errors %ld, valid %d, in use peak %.1f MB end %.1f MB, heap committed peak %.1f MB end %.1f MB reserved %.1f MB, %.2f s\n", argv[3], n, ops, live, bad, HeapValidate( rheap, 0, NULL ), peak_used / 1048576., used / 1048576., (c > peak_commit ? c : peak_commit) / 1048576., c / 1048576., r / 1048576., t / 1e6 );
    return bad != 0;
}
