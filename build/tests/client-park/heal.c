/* heal OPS: a native client. Surface S (a panel) is a desync subsurface of the shown window A. Then OPS, one letter after the other,
   and last S goes into the shown window B. Is it drawn there, and does it get frame callbacks?
   H = window A is hidden (role gone, no buffer)   O = window A gets its wl_surface destroyed   d = S leaves the surface it is under
   k = S goes under the parking surface (one for all, has had its pixel from the start)
   K = S goes under a parking surface of its own that gets its pixel afterwards   L = the same, but it has the pixel before
   h = K, and at once out of it again; that parking surface is destroyed (what the driver does)
   c = S commits a new picture   e = S commits nothing   n = S commits "no buffer", then a picture   r = roundtrip   w = 100 ms
   R = the common parking surface loses its pixel and gets it again
   T = a second panel under the common parking surface from the start presents all the time; its answers are counted
   Build: cc heal.c xdg-shell.c -lwayland-client (xdg-shell.h/.c from wayland-scanner) */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <poll.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/mman.h>
#include <wayland-client.h>
#include "xdg-shell.h"
static struct wl_compositor *comp; static struct wl_shm *shm; static struct xdg_wm_base *wm; static struct wl_subcompositor *sub; static struct wl_display *d; static struct wl_shm_pool *pool;
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
static void g(void *x, struct wl_registry *r, uint32_t n, const char *i, uint32_t v){
 if(!strcmp(i,"wl_compositor")) comp=wl_registry_bind(r,n,&wl_compositor_interface,4);
 if(!strcmp(i,"wl_subcompositor")) sub=wl_registry_bind(r,n,&wl_subcompositor_interface,1);
 if(!strcmp(i,"wl_shm")) shm=wl_registry_bind(r,n,&wl_shm_interface,1);
 if(!strcmp(i,"xdg_wm_base")) wm=wl_registry_bind(r,n,&xdg_wm_base_interface,1);}
static void gr(void *x, struct wl_registry *r, uint32_t n){} static const struct wl_registry_listener rl={g,gr};
static void ping(void *x, struct xdg_wm_base *b, uint32_t s){xdg_wm_base_pong(b,s);} static const struct xdg_wm_base_listener wl={ping};
static void xc(void *x, struct xdg_surface *s, uint32_t n){xdg_surface_ack_configure(s,n);*(int*)x=1;} static const struct xdg_surface_listener xl={xc};
static void tc(void *x, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *a){} static void tx(void *x, struct xdg_toplevel *t){} static const struct xdg_toplevel_listener tl={tc,tx};
static void fd(void *x, struct wl_callback *c, uint32_t t){ ++*(int*)x; wl_callback_destroy(c);} static const struct wl_callback_listener fl={fd};
static struct wl_buffer *buf(int k,int w,int h){ return wl_shm_pool_create_buffer(pool,k*400*300*4,w,h,w*4,WL_SHM_FORMAT_XRGB8888); }
static void put(struct wl_surface *s, struct wl_buffer *b){ wl_surface_attach(s,b,0,0); wl_surface_damage_buffer(s,0,0,400,300); wl_surface_commit(s); }
static struct wl_surface *T; static int tn, tf;
static void run(double ms){ double e=now()+ms, n=0; while(now()<e){ if(T&&now()>n){ n=now()+16; wl_callback_add_listener(wl_surface_frame(T),&fl,&tf); put(T,buf(tn++&1?1:2,200,100)); }
  wl_display_flush(d); struct pollfd p={wl_display_get_fd(d),POLLIN,0}; while(wl_display_prepare_read(d)) wl_display_dispatch_pending(d); if(poll(&p,1,5)>0) wl_display_read_events(d); else wl_display_cancel_read(d); if(wl_display_dispatch_pending(d)<0){ printf("connection lost: error %d\n",wl_display_get_error(d)); _exit(5);} } }
struct win{ struct wl_surface *s; struct xdg_surface *x; struct xdg_toplevel *t; int conf; };
static void win(struct win *w, const char *n){ w->s=wl_compositor_create_surface(comp); w->x=xdg_wm_base_get_xdg_surface(wm,w->s); xdg_surface_add_listener(w->x,&xl,&w->conf); w->t=xdg_surface_get_toplevel(w->x); xdg_toplevel_add_listener(w->t,&tl,0); xdg_toplevel_set_title(w->t,n); wl_surface_commit(w->s); while(!w->conf) wl_display_dispatch(d); put(w->s,buf(0,400,300)); }
int main(int c, char **v){ static struct win A,B; const char *M=v[1]; int sf=0; d=wl_display_connect(NULL); if(!d){puts("no display");return 2;} struct wl_registry *r=wl_display_get_registry(d); wl_registry_add_listener(r,&rl,0); wl_display_roundtrip(d); xdg_wm_base_add_listener(wm,&wl,0);
 int sz=400*300*4*4, f=memfd_create("b",0); if(ftruncate(f,sz)) return 3; unsigned *m=mmap(0,sz,3,MAP_SHARED,f,0); unsigned col[4]={0xffc0c0c0,0xffff0000,0xff00ff00,0x00000000}; for(int k=0;k<4;k++) for(int i=0;i<120000;i++) m[k*120000+i]=col[k]; pool=wl_shm_create_pool(shm,f,sz);
 win(&A,"vkt one"); win(&B,"vkt two"); struct wl_surface *P=wl_compositor_create_surface(comp), *S=wl_compositor_create_surface(comp); struct wl_subsurface *ss=wl_subcompositor_get_subsurface(sub,S,A.s); wl_subsurface_set_desync(ss); wl_subsurface_set_position(ss,50,50);
 put(P,buf(3,1,1)); if(strchr(M,'T')){ T=wl_compositor_create_surface(comp); wl_subsurface_set_desync(wl_subcompositor_get_subsurface(sub,T,P)); } wl_surface_commit(A.s); put(S,buf(1,200,100)); run(500); tn=tf=0;
 for(const char *p=M;*p;p++) switch(*p){
  case 'H': xdg_toplevel_destroy(A.t); xdg_surface_destroy(A.x); wl_surface_attach(A.s,0,0,0); wl_surface_commit(A.s); break;
  case 'O': wl_surface_destroy(A.s); break;
  case 'd': wl_subsurface_destroy(ss); ss=0; break;
  case 'k': ss=wl_subcompositor_get_subsurface(sub,S,P); wl_subsurface_set_desync(ss); break;
  case 'K': { struct wl_surface *q=wl_compositor_create_surface(comp); ss=wl_subcompositor_get_subsurface(sub,S,q); wl_subsurface_set_desync(ss); put(q,buf(3,1,1)); } break;
  case 'L': { struct wl_surface *q=wl_compositor_create_surface(comp); put(q,buf(3,1,1)); ss=wl_subcompositor_get_subsurface(sub,S,q); wl_subsurface_set_desync(ss); } break;
  case 'h': { struct wl_surface *q=wl_compositor_create_surface(comp); ss=wl_subcompositor_get_subsurface(sub,S,q); wl_subsurface_set_desync(ss); put(q,buf(3,1,1)); wl_subsurface_destroy(ss); ss=0; wl_surface_destroy(q); } break;
  case 'R': wl_surface_attach(P,0,0,0); wl_surface_commit(P); put(P,buf(3,1,1)); break;
  case 'c': put(S,buf(1,200,100)); break; case 'e': wl_surface_commit(S); break; case 'n': wl_surface_attach(S,0,0,0); wl_surface_commit(S); put(S,buf(1,200,100)); break;
  case 'r': wl_display_roundtrip(d); break; case 'w': run(100); break; }
 if(ss) wl_subsurface_destroy(ss); ss=wl_subcompositor_get_subsurface(sub,S,B.s); wl_subsurface_set_desync(ss); wl_subsurface_set_position(ss,50,50); wl_surface_commit(B.s);
 int idle=getenv("IDLE")!=0; for(int i=0;i<10;i++){ if(!idle){ wl_callback_add_listener(wl_surface_frame(S),&fl,&sf); put(S,buf(2,200,100)); } run(40); }
 printf("%s%s: frame callbacks %d of 10",M,idle?" idle":"",sf); if(T) printf(", second panel %d of %d",tf,tn); printf(" PICTURE NOW\n"); fflush(stdout); run(1500); return 0; }
