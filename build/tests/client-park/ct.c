/* ct MODE: commit a buffer on a wl_surface of a given kind, with or without a target time.
   top = mapped toplevel, none = surface without a role, gone = toplevel role destroyed; suffix + = with target time */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include <wayland-client.h>
#include "xdg-shell.h"
#include "commit-timing-v1.h"
static struct wl_compositor *comp; static struct wl_shm *shm; static struct xdg_wm_base *wm; static struct wl_subcompositor *sub; static struct wp_commit_timing_manager_v1 *ct;
static int conf;
static void g(void *d, struct wl_registry *r, uint32_t n, const char *i, uint32_t v){
 if(!strcmp(i,"wl_compositor")) comp=wl_registry_bind(r,n,&wl_compositor_interface,4);
 if(!strcmp(i,"wl_subcompositor")) sub=wl_registry_bind(r,n,&wl_subcompositor_interface,1);
 if(!strcmp(i,"wl_shm")) shm=wl_registry_bind(r,n,&wl_shm_interface,1);
 if(!strcmp(i,"xdg_wm_base")) wm=wl_registry_bind(r,n,&xdg_wm_base_interface,1);
 if(!strcmp(i,"wp_commit_timing_manager_v1")) ct=wl_registry_bind(r,n,&wp_commit_timing_manager_v1_interface,1);}
static void gr(void *d, struct wl_registry *r, uint32_t n){}
static const struct wl_registry_listener rl={g,gr};
static void ping(void *d, struct xdg_wm_base *b, uint32_t s){xdg_wm_base_pong(b,s);} static const struct xdg_wm_base_listener wl={ping};
static void xc(void *d, struct xdg_surface *s, uint32_t n){xdg_surface_ack_configure(s,n);conf=1;} static const struct xdg_surface_listener xl={xc};
static void tc(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *a){} static void tx(void *d, struct xdg_toplevel *t){}
static const struct xdg_toplevel_listener tl={tc,tx};
int main(int c, char **v){
 struct wl_display *d=wl_display_connect(NULL); if(!d){puts("no display");return 2;}
 struct wl_registry *r=wl_display_get_registry(d); wl_registry_add_listener(r,&rl,0); wl_display_roundtrip(d);
 int timed=strchr(v[1],'+')!=0; printf("%s commit-timing offered: %s\n",v[1],ct?"yes":"no"); if(timed&&!ct) return 3;
 int W=300,H=200,sz=W*H*4,fd=memfd_create("b",0); ftruncate(fd,sz); memset(mmap(0,sz,3,MAP_SHARED,fd,0),0x80,sz);
 struct wl_shm_pool *p=wl_shm_create_pool(shm,fd,sz); struct wl_buffer *b=wl_shm_pool_create_buffer(p,0,W,H,W*4,1);
 struct wl_surface *s=wl_compositor_create_surface(comp);
 struct wl_subsurface *ss=0;
 if(!strncmp(v[1],"park",4)||!strncmp(v[1],"unpark",6)||!strncmp(v[1],"orphan",6)){ struct wl_surface *par=wl_compositor_create_surface(comp); ss=wl_subcompositor_get_subsurface(sub,s,par); wl_subsurface_set_desync(ss);
  if(v[1][0]=='u') wl_subsurface_destroy(ss); if(v[1][0]=='o') wl_surface_destroy(par); wl_display_roundtrip(d);
 } else if(strncmp(v[1],"none",4)&&strncmp(v[1],"gap",3)&&strncmp(v[1],"repark",6)){ xdg_wm_base_add_listener(wm,&wl,0);
  struct xdg_surface *x=xdg_wm_base_get_xdg_surface(wm,s); xdg_surface_add_listener(x,&xl,0); struct xdg_toplevel *t=xdg_surface_get_toplevel(x); xdg_toplevel_add_listener(t,&tl,0);
  wl_surface_commit(s); while(!conf) if(wl_display_dispatch(d)<0) return 4;
  wl_surface_attach(s,b,0,0); wl_surface_commit(s); wl_display_roundtrip(d); usleep(400000);
  if(!strncmp(v[1],"gone",4)){ xdg_toplevel_destroy(t); xdg_surface_destroy(x); wl_surface_attach(s,NULL,0,0); wl_surface_commit(s); wl_display_roundtrip(d);} }
 struct wp_commit_timer_v1 *tm=timed?wp_commit_timing_manager_v1_get_timer(ct,s):0;
 struct wl_surface *par2=wl_compositor_create_surface(comp); int gap=!strncmp(v[1],"gap",3), rep=!strncmp(v[1],"repark",6);
 if(gap||rep){ ss=wl_subcompositor_get_subsurface(sub,s,par2); wl_subsurface_set_desync(ss); }
 for(int i=0;i<40;i++){ struct timespec n; if(gap&&i%2) wl_subsurface_destroy(ss); if(rep){ wl_subsurface_destroy(ss); ss=wl_subcompositor_get_subsurface(sub,s,par2); wl_subsurface_set_desync(ss); } clock_gettime(CLOCK_MONOTONIC,&n); n.tv_nsec+=30000000; if(n.tv_nsec>=1000000000){n.tv_sec++;n.tv_nsec-=1000000000;}
  if(tm) wp_commit_timer_v1_set_timestamp(tm,(uint64_t)n.tv_sec>>32,n.tv_sec,n.tv_nsec);
  wl_surface_attach(s,b,0,0); wl_surface_damage(s,0,0,W,H); wl_surface_commit(s); if(gap&&i%2){ ss=wl_subcompositor_get_subsurface(sub,s,par2); wl_subsurface_set_desync(ss); } if(wl_display_roundtrip(d)<0){printf("%s connection lost at commit %d, error %d\n",v[1],i,wl_display_get_error(d));return 1;} usleep(20000);}
 printf("%s done, compositor still there\n",v[1]); return 0;}
