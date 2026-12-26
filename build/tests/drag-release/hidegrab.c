/* hidegrab.c MODE: a native client. A fullscreen window with two subsurfaces, "panel" (200,200 400x300) and "other" (1000,500 500x400).
   When a button goes down on the panel, it is hidden 200 ms later in the way MODE says; the button is still down. Prints every pointer
   event with the surface it is for. Which of them still come, and does the release?
   n = not hidden   B = empty input region only   E = transparent picture, empty input region   K = transparent, input region left alone
   P = transparent, input region of one pixel     O = transparent, input region of one pixel outside of the surface
   D = its role goes and it has no buffer         W = its wl_surface is destroyed
   Z = no buffer, it keeps its role               d = its role goes, it keeps its buffer
   L = E, and D at the first leave with the button down (what the driver did up to 273)
   M = not hidden, and D when the pointer has been 200 ms on another surface with the button down
   R = E, and D at the release, whatever surface that comes to (what it should do)
   A second letter: t = the panel is a window of its own (full screen, above the other), p = it is an xdg_popup. "Role" is then that one.
   Build: cc hidegrab.c xdg-shell.c -lwayland-client (xdg-shell.h/.c from wayland-scanner) */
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
static struct wl_compositor *comp; static struct wl_shm *shm; static struct xdg_wm_base *wm; static struct wl_subcompositor *sub; static struct wl_seat *seat; static struct wl_display *d;
static struct wl_surface *A,*F,*G,*in; static struct wl_subsurface *fs; static struct xdg_surface *fx; static int fconf; static struct xdg_toplevel *ft; static struct xdg_popup *fp; static double tdown,t0; static int down,hidden,late,nm[4],rel,lost,conf; static double lx,ly,rx,ry;
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
static int idx(struct wl_surface *s){return s==A?0:s==F?1:s==G?2:3;} static const char *nam[4]={"main","panel","other","none"};
static void g(void *x,struct wl_registry *r,uint32_t n,const char *i,uint32_t v){
 if(!strcmp(i,"wl_compositor")) comp=wl_registry_bind(r,n,&wl_compositor_interface,4); if(!strcmp(i,"wl_subcompositor")) sub=wl_registry_bind(r,n,&wl_subcompositor_interface,1);
 if(!strcmp(i,"wl_shm")) shm=wl_registry_bind(r,n,&wl_shm_interface,1); if(!strcmp(i,"xdg_wm_base")) wm=wl_registry_bind(r,n,&xdg_wm_base_interface,1); if(!strcmp(i,"wl_seat")&&!seat) seat=wl_registry_bind(r,n,&wl_seat_interface,5);}
static void gr(void *x,struct wl_registry *r,uint32_t n){} static const struct wl_registry_listener rl={g,gr};
static void ping(void *x,struct xdg_wm_base *b,uint32_t s){xdg_wm_base_pong(b,s);} static const struct xdg_wm_base_listener wl={ping};
static void xc(void *x,struct xdg_surface *s,uint32_t n){xdg_surface_ack_configure(s,n);*(x?(int*)x:&conf)=1;} static const struct xdg_surface_listener xl={xc};
static void tc(void *x,struct xdg_toplevel *t,int32_t w,int32_t h,struct wl_array *a){} static void tx(void *x,struct xdg_toplevel *t){} static const struct xdg_toplevel_listener tl={tc,tx};
#define T (now()-t0)
static void en(void *x,struct wl_pointer *p,uint32_t s,struct wl_surface *w,wl_fixed_t a,wl_fixed_t b){in=w;printf(" %5.0f enter %s %.0f,%.0f\n",T,nam[idx(w)],wl_fixed_to_double(a),wl_fixed_to_double(b));fflush(stdout);}
static void le(void *x,struct wl_pointer *p,uint32_t s,struct wl_surface *w){in=0;if(down&&!rel){lost=1;if(!late)late=1;}printf(" %5.0f leave %s\n",T,nam[w?idx(w):3]);fflush(stdout);}
static void mo(void *x,struct wl_pointer *p,uint32_t t,wl_fixed_t a,wl_fixed_t b){if(hidden&&down&&!rel)nm[idx(in)]++;lx=wl_fixed_to_double(a);ly=wl_fixed_to_double(b);}
static void bu(void *x,struct wl_pointer *p,uint32_t s,uint32_t t,uint32_t b,uint32_t st){printf(" %5.0f button %x %s on %s at %.0f,%.0f\n",T,b,st?"down":"UP",nam[idx(in)],lx,ly);fflush(stdout);if(st&&in==F&&!down){down=1;tdown=now();}else if(!st&&down){rel++;rx=lx;ry=ly;}}
static void ax(void *x,struct wl_pointer *p,uint32_t t,uint32_t a,wl_fixed_t v){} static void fr(void *x,struct wl_pointer *p){} static void as(void *x,struct wl_pointer *p,uint32_t a){} static void ap(void *x,struct wl_pointer *p,uint32_t t,uint32_t a){} static void ad(void *x,struct wl_pointer *p,uint32_t a,int32_t v){}
static const struct wl_pointer_listener pl={en,le,mo,bu,ax,fr,as,ap,ad};
static struct wl_buffer *buf(int w,int h,unsigned c){int f=memfd_create("b",0);if(ftruncate(f,w*h*4))_exit(3);unsigned *m=mmap(0,w*h*4,3,MAP_SHARED,f,0);for(int i=0;i<w*h;i++)m[i]=c;munmap(m,w*h*4);struct wl_shm_pool *p=wl_shm_create_pool(shm,f,w*h*4);struct wl_buffer *b=wl_shm_pool_create_buffer(p,0,w,h,w*4,WL_SHM_FORMAT_ARGB8888);wl_shm_pool_destroy(p);close(f);return b;}
static void put(struct wl_surface *s,struct wl_buffer *b,int w,int h){wl_surface_attach(s,b,0,0);wl_surface_damage_buffer(s,0,0,w,h);wl_surface_commit(s);}
static void region(int x,int y,int w,int h){struct wl_region *r=wl_compositor_create_region(comp);if(w)wl_region_add(r,x,y,w,h);wl_surface_set_input_region(F,r);wl_region_destroy(r);}
static void run(double ms){double e=now()+ms;while(now()<e){wl_display_flush(d);struct pollfd p={wl_display_get_fd(d),POLLIN,0};while(wl_display_prepare_read(d))wl_display_dispatch_pending(d);if(poll(&p,1,5)>0)wl_display_read_events(d);else wl_display_cancel_read(d);if(wl_display_dispatch_pending(d)<0){printf("connection lost\n");_exit(5);}}}
static void pc(void *x,struct xdg_popup *p,int32_t a,int32_t b,int32_t w,int32_t h){} static void pd(void *x,struct xdg_popup *p){printf(" %5.0f popup_done\n",T);} static const struct xdg_popup_listener ppl={pc,pd};
static void norole(void){if(fs)wl_subsurface_destroy(fs);if(ft)xdg_toplevel_destroy(ft);if(fp)xdg_popup_destroy(fp);if(fx)xdg_surface_destroy(fx);fs=0;ft=0;fp=0;fx=0;}
int main(int c,char **v){char M=v[1][0];t0=now();d=wl_display_connect(0);if(!d){puts("no display");return 2;}struct wl_registry *r=wl_display_get_registry(d);wl_registry_add_listener(r,&rl,0);wl_display_roundtrip(d);xdg_wm_base_add_listener(wm,&wl,0);
 wl_pointer_add_listener(wl_seat_get_pointer(seat),&pl,0);A=wl_compositor_create_surface(comp);struct xdg_surface *xs=xdg_wm_base_get_xdg_surface(wm,A);xdg_surface_add_listener(xs,&xl,0);struct xdg_toplevel *t=xdg_surface_get_toplevel(xs);xdg_toplevel_add_listener(t,&tl,0);xdg_toplevel_set_title(t,"hidegrab");xdg_toplevel_set_app_id(t,"hidegrab");xdg_toplevel_set_fullscreen(t,0);wl_surface_commit(A);while(!conf)wl_display_dispatch(d);
 char K=v[1][1];int pw=K=='t'?1920:400,ph=K=='t'?1080:300;put(A,buf(1920,1080,0xffc0c0c0),1920,1080);F=wl_compositor_create_surface(comp);
 if(K){fx=xdg_wm_base_get_xdg_surface(wm,F);xdg_surface_add_listener(fx,&xl,&fconf);if(K=='t'){ft=xdg_surface_get_toplevel(fx);xdg_toplevel_add_listener(ft,&tl,0);xdg_toplevel_set_title(ft,"hidegrab panel");xdg_toplevel_set_fullscreen(ft,0);}
  else{struct xdg_positioner *q=xdg_wm_base_create_positioner(wm);xdg_positioner_set_size(q,400,300);xdg_positioner_set_anchor_rect(q,200,200,1,1);xdg_positioner_set_anchor(q,XDG_POSITIONER_ANCHOR_TOP_LEFT);xdg_positioner_set_gravity(q,XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT);fp=xdg_surface_get_popup(fx,xs,q);xdg_popup_add_listener(fp,&ppl,0);}
  run(300);wl_surface_commit(F);while(!fconf)wl_display_dispatch(d);}
 else{fs=wl_subcompositor_get_subsurface(sub,F,A);wl_subsurface_set_desync(fs);wl_subsurface_set_position(fs,200,200);}G=wl_compositor_create_surface(comp);struct wl_subsurface *gs=wl_subcompositor_get_subsurface(sub,G,A);wl_subsurface_set_desync(gs);wl_subsurface_set_position(gs,1000,500);
 put(F,buf(pw,ph,0xffff0000),pw,ph);put(G,buf(500,400,0xff0000ff),500,400);put(A,buf(1920,1080,0xffc0c0c0),1920,1080);run(700);t0=now();printf("READY\n");fflush(stdout);
 double e=now()+(c>2?atof(v[2]):6000);while(now()<e){run(10);if(down&&!hidden&&now()-tdown>200){hidden=1;struct wl_buffer *b=strchr("EKPOLR",M)?buf(pw,ph,0):0;
  if(strchr("BELR",M))region(0,0,0,0);if(M=='P')region(0,0,1,1);if(M=='O')region(-10,-10,1,1);if(b)put(F,b,pw,ph);else if(M=='B')wl_surface_commit(F);
  if(M=='D'||M=='W'){norole();if(M=='W'){wl_surface_destroy(F);F=(void*)1;}else{wl_surface_attach(F,0,0,0);wl_surface_commit(F);}}if(M=='Z'){wl_surface_attach(F,0,0,0);wl_surface_commit(F);}if(M=='d')norole();wl_surface_commit(A);printf(" %5.0f HIDDEN %c\n",T,M);fflush(stdout);}
  static double tl0;if(late==1&&!tl0)tl0=now();
  if(late==1&&((M=='L'&&hidden)||(M=='M'&&now()-tl0>200))||(M=='R'&&rel&&late<2)){late=2;if(M=='M')memset(nm,0,sizeof(nm));norole();wl_surface_attach(F,0,0,0);wl_surface_commit(F);wl_surface_commit(A);printf(" %5.0f GONE\n",T);fflush(stdout);}}
 printf("RESULT %s: after the hide, button down: motions main %d panel %d other %d, leave %s, release %s, last at %.0f,%.0f\n",v[1],nm[0],nm[1],nm[2],lost?"YES":"no",rel?"yes":"LOST",rx,ry);return 0;}
