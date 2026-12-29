/* lab only, LD_PRELOAD: after 8 s and 9 s the main thread prints its own stack (no debugger needed) */
#define _GNU_SOURCE
#include <execinfo.h>
#include <signal.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <string.h>
#include <stdio.h>
static void h(int s){ void *b[40]; int n=backtrace(b,40); char m[64]; int l=snprintf(m,64,"SELFSTACK pid %d\n",getpid()); write(2,m,l); backtrace_symbols_fd(b,n,2); }
static void *t(void *a){ for(int i=0;i<2;i++){ sleep(i?1:8); char c[32]=""; FILE *f=fopen("/proc/self/comm","r"); if(f){fgets(c,32,f);fclose(f);} if(strncmp(c,"glt",3)) return 0;
  struct sigaction sa={0}; sa.sa_handler=h; sa.sa_flags=SA_RESTART|SA_ONSTACK; sigaction(SIGRTMIN+9,&sa,0); syscall(SYS_tgkill,getpid(),getpid(),SIGRTMIN+9);} return 0; }
static void go(void){ pthread_t p; pthread_create(&p,0,t,0); }
__attribute__((constructor)) static void c(void){ void *b[2]; backtrace(b,2); go(); pthread_atfork(0,0,go); }
