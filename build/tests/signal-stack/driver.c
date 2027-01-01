/* A stand-in for an OpenCL driver whose compiler is LLVM. Like llvm::sys::RemoveFileOnSignal() it gives the calling thread a
 * malloc()ed signal stack and leaves it there. BAIT is what stale memory in that stack points to.
 * TEST_ZERO=1: the stale memory is all 0.
 * -DUSE_LLVM: call the real LLVM function instead (handlers change hands too). */
#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#ifdef __i386__
#define BAIT ((char *)0xa0000000)  /* above the 2 GB that Wine reserves for the program */
#else
#define BAIT ((char *)0x100000000000)
#endif
#define SIZE 0x138c0

#ifdef USE_LLVM
struct ref { const char *data; size_t len; };
extern char remove_file_on_signal( struct ref, void * ) __asm__("_ZN4llvm3sys18RemoveFileOnSignalENS_9StringRefEPNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE");
#endif

static void __attribute__((noinline)) dirty_stack(void)
{
    void *volatile stale[0x60000 / sizeof(void *)];
    for (size_t i = 0; i < sizeof(stale) / sizeof(stale[0]); i++) stale[i] = BAIT;
}

/* a worker thread of the driver: Wine did not make it and it has no signal stack */
static void *worker( void *arg )
{
    char *volatile *slot = (char *volatile *)(BAIT + 0x800);
    dirty_stack();
    for (int i = 0; i < 10000 && !*slot; i++) usleep( 1000 );
    if (*slot) { **slot = 1; __sync_synchronize(); *(volatile int *)(BAIT + 0x808) = 1; }
    return NULL;
}

static void init(void)
{
    static int done;
    pthread_t thread;
    if (done++) return;
    if (mmap( BAIT, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0 ) != BAIT) { perror( "bait" ); return; }
    BAIT[0x340] = 0x28;
    if (getenv( "TEST_WORKER" )) { pthread_create( &thread, NULL, worker, NULL ); return; }
    void **p = malloc( SIZE );
    for (size_t i = 0; i < SIZE / sizeof(*p); i++) p[i] = getenv( "TEST_ZERO" ) ? NULL : BAIT;
#ifdef USE_LLVM
    free( p );  /* LLVM's own malloc() takes the block that was freed last */
    remove_file_on_signal( (struct ref){ "/nonexistent/signal-stack", 25 }, NULL );
#else
    stack_t ss = { .ss_sp = p, .ss_size = SIZE };
    if (sigaltstack( &ss, NULL )) perror( "sigaltstack" );
#endif
    stack_t now;
    sigaltstack( NULL, &now );
    fprintf( stderr, "driver: signal stack is now %p size %#zx, first word %p\n", now.ss_sp, now.ss_size, ((void **)now.ss_sp)[100] );
}

int clIcdGetPlatformIDsKHR( unsigned n, void **p, unsigned *count ) { init(); if (count) *count = 0; return -1001; }
int clGetPlatformIDs( unsigned n, void **p, unsigned *count ) { return clIcdGetPlatformIDsKHR( n, p, count ); }
int clGetPlatformInfo( void *p, unsigned i, size_t s, void *v, size_t *r ) { return -30; }
void *clGetExtensionFunctionAddress( const char *name )
{
    if (!strcmp( name, "clIcdGetPlatformIDsKHR" )) return clIcdGetPlatformIDsKHR;
    if (!strcmp( name, "clGetPlatformInfo" )) return clGetPlatformInfo;
    return NULL;
}
