/* move MODE: what happens to a commit of a surface that is not shown when the surface moves into a shown window?
   bare = the surface had no role; park = it was a subsurface of a parent that is never shown; Suffixes: b = with fifo-v1 barriers, 2 = a second commit pending behind the first, c = an empty commit on the surface after the move, r = commit with the same buffer after the move,
   s = the parking subsurface is synchronized (never set_desync), p = the parking parent is committed once before the move, a = the parking parent has a 1x1 buffer (still no role), q = the parking parent is committed after the parking subsurface is gone,
   x = an empty commit of the surface while it is out of both, w = 100 ms out of both, T = the window is committed again 100 ms later,
   h = the surface was shown in the window before (hidden, shown again),
   L = the window is mapped only by the commit after the move.
   Prints per commit: frame callback, feedback, buffer release, with the time after the move. */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <poll.h>
#include <unistd.h>
#include <sys/mman.h>
#include <wayland-client.h>
#include "xdg-shell.h"
#include "fifo-v1.h"
#include "presentation-time.h"
static struct wl_compositor *comp; static struct wl_shm *shm; static struct xdg_wm_base *wm; static struct wl_subcompositor *sub; static struct wp_fifo_manager_v1 *fm; static struct wp_presentation *pr;
static int conf; static double t0; static struct wl_display *d;
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
static void g(void *x, struct wl_registry *r, uint32_t n, const char *i, uint32_t v){
 if(!strcmp(i,"wl_compositor")) comp=wl_registry_bind(r,n,&wl_compositor_interface,4);
 if(!strcmp(i,"wl_subcompositor")) sub=wl_registry_bind(r,n,&wl_subcompositor_interface,1);
 if(!strcmp(i,"wl_shm")) shm=wl_registry_bind(r,n,&wl_shm_interface,1);
 if(!strcmp(i,"xdg_wm_base")) wm=wl_registry_bind(r,n,&xdg_wm_base_interface,1);
 if(!strcmp(i,"wp_fifo_manager_v1")) fm=wl_registry_bind(r,n,&wp_fifo_manager_v1_interface,1);
 if(!strcmp(i,"wp_presentation")) pr=wl_registry_bind(r,n,&wp_presentation_interface,1);}
static void gr(void *x, struct wl_registry *r, uint32_t n){}
static const struct wl_registry_listener rl={g,gr};
static void ping(void *x, struct xdg_wm_base *b, uint32_t s){xdg_wm_base_pong(b,s);} static const struct xdg_wm_base_listener wl={ping};
static void xc(void *x, struct xdg_surface *s, uint32_t n){xdg_surface_ack_configure(s,n);conf=1;} static const struct xdg_surface_listener xl={xc};
static void tc(void *x, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *a){} static void tx(void *x, struct xdg_toplevel *t){}
static const struct xdg_toplevel_listener tl={tc,tx};
struct cm{int n; char fr[24],fb[24],rl[24];}; static struct cm cs[16];
static void fdone(void *x, struct wl_callback *c, uint32_t t){struct cm*m=x; snprintf(m->fr,24,"%.0f",now()-t0);} static const struct wl_callback_listener fl={fdone};
static void so(void *x, struct wp_presentation_feedback *f, struct wl_output *o){}
static void pd(void *x, struct wp_presentation_feedback *f, uint32_t a,uint32_t b,uint32_t c,uint32_t e,uint32_t h,uint32_t i,uint32_t j){struct cm*m=x; snprintf(m->fb,24,"presented@%.0f",now()-t0);}
static void di(void *x, struct wp_presentation_feedback *f){struct cm*m=x; snprintf(m->fb,24,"discarded@%.0f",now()-t0);} static const struct wp_presentation_feedback_listener pl={so,pd,di};
static void rel(void *x, struct wl_buffer *b){struct cm*m=x; snprintf(m->rl,24,"%.0f",now()-t0);} static const struct wl_buffer_listener bl={rel};
static struct wl_shm_pool *pool; static int nc, W=300,H=200;
static void run(double ms){double e=now()+ms; while(now()<e){ wl_display_flush(d); struct pollfd p={wl_display_get_fd(d),POLLIN,0}; while(wl_display_prepare_read(d)) wl_display_dispatch_pending(d); if(poll(&p,1,5)>0) wl_display_read_events(d); else wl_display_cancel_read(d); if(wl_display_dispatch_pending(d)<0){printf("connection lost, error %d\n",wl_display_get_error(d));_exit(1);} } }
static void present(struct wl_surface *s, struct wp_fifo_v1 *f, int wait){ struct cm*m=&cs[nc]; m->n=nc++; strcpy(m->fr,"NEVER"); strcpy(m->fb,"NEVER"); strcpy(m->rl,"-");
 struct wl_buffer *b=wl_shm_pool_create_buffer(pool,0,W,H,W*4,1); wl_buffer_add_listener(b,&bl,m); wl_surface_attach(s,b,0,0); wl_surface_damage_buffer(s,0,0,W,H);
 wl_callback_add_listener(wl_surface_frame(s),&fl,m); if(pr) wp_presentation_feedback_add_listener(wp_presentation_feedback(pr,s),&pl,m); if(f){ if(wait) wp_fifo_v1_wait_barrier(f); wp_fifo_v1_set_barrier(f);} wl_surface_commit(s); }
int main(int c, char **v){ const char *M=v[1], *o=strchr(M,'+'); o=o?o:""; d=wl_display_connect(NULL); if(!d){puts("no display");return 2;}
 struct wl_registry *r=wl_display_get_registry(d); wl_registry_add_listener(r,&rl,0); wl_display_roundtrip(d); int fifo=strchr(o,'b')!=0; if(fifo&&!fm){printf("%s: no fifo-v1\n",M);return 3;}
 int sz=W*H*4,fd=memfd_create("b",0); ftruncate(fd,sz); memset(mmap(0,sz,3,MAP_SHARED,fd,0),0x80,sz); pool=wl_shm_create_pool(shm,fd,sz);
 struct wl_surface *top=wl_compositor_create_surface(comp), *s=wl_compositor_create_surface(comp), *par=wl_compositor_create_surface(comp); struct wl_subsurface *ss=0;
 xdg_wm_base_add_listener(wm,&wl,0); struct xdg_surface *x=xdg_wm_base_get_xdg_surface(wm,top); xdg_surface_add_listener(x,&xl,0); struct xdg_toplevel *t=xdg_surface_get_toplevel(x); xdg_toplevel_add_listener(t,&tl,0);
 wl_surface_commit(top); while(!conf) if(wl_display_dispatch(d)<0) return 4; wl_surface_attach(top,wl_shm_pool_create_buffer(pool,0,W,H,W*4,1),0,0); wl_surface_damage_buffer(top,0,0,W,H); if(!strchr(o,'L')) wl_surface_commit(top);
 if(strchr(o,'a')){ wl_surface_attach(par,wl_shm_pool_create_buffer(pool,0,1,1,4,1),0,0); wl_surface_damage_buffer(par,0,0,1,1); wl_surface_commit(par);}
 if(M[0]=='p'){ ss=wl_subcompositor_get_subsurface(sub,s,par); if(!strchr(o,'s')) wl_subsurface_set_desync(ss);} struct wp_fifo_v1 *f=fifo?wp_fifo_manager_v1_get_fifo(fm,s):0; run(500);
 if(strchr(o,'h')){ /* shown in the window first, then out of it: bare, or parked again */
  if(ss) wl_subsurface_destroy(ss); ss=wl_subcompositor_get_subsurface(sub,s,top); wl_subsurface_set_desync(ss); wl_surface_commit(top); present(s,f,0); run(400); wl_subsurface_destroy(ss); ss=0;
  if(M[0]=='p'){ ss=wl_subcompositor_get_subsurface(sub,s,par); wl_subsurface_set_desync(ss);} nc=0; }
 t0=now(); present(s,f,0); if(strchr(o,'2')) present(s,f,1); run(1000); if(strchr(o,'p')) wl_surface_commit(par);
 printf("%s: 1 s after the commit, not shown: frame %s feedback %s\n",M,cs[0].fr,cs[0].fb); t0=now();
 if(ss) wl_subsurface_destroy(ss); if(strchr(o,'q')) wl_surface_commit(par); if(strchr(o,'x')) wl_surface_commit(s); if(strchr(o,'w')) run(100); ss=wl_subcompositor_get_subsurface(sub,s,top); wl_subsurface_set_desync(ss); wl_surface_commit(top);
 if(strchr(o,'T')){run(100);wl_surface_commit(top);} if(strchr(o,'M')){run(100);wl_surface_attach(top,0,0,0);wl_surface_commit(top);conf=0;while(!conf&&wl_display_roundtrip(d)>=0&&now()-t0<500);wl_surface_attach(top,wl_shm_pool_create_buffer(pool,0,W,H,W*4,1),0,0);wl_surface_damage_buffer(top,0,0,W,H);wl_surface_commit(top);} if(strchr(o,'c')) wl_surface_commit(s); if(strchr(o,'r')) present(s,f,1); run(2500); printf("%s moved:",M); for(int i=0;i<nc;i++) printf(" [%d frame %s feedback %s release %s]",i,cs[i].fr,cs[i].fb,cs[i].rl); puts("");
 int k=nc; t0=now(); present(s,f,1); run(1500); printf("%s next commit:",M); for(int i=0;i<=k;i++) printf(" [%d frame %s feedback %s]",i,cs[i].fr,cs[i].fb); puts(""); return 0;}
