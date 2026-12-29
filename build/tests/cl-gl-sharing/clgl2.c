/* clgl2.c: cl_khr_gl_sharing coverage: formats, targets, buffers, renderbuffers, other threads, state, lifetime, speed */
#include <windows.h>
#include <tlhelp32.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
typedef intptr_t P; typedef void *H; typedef int I; typedef unsigned U;
#define F(r,n,a) typedef r (WINAPI *n##_t) a; static n##_t n
F(I,clGetPlatformIDs,(U,H*,U*)); F(I,clGetDeviceIDs,(H,uint64_t,U,H*,U*)); F(I,clGetPlatformInfo,(H,U,size_t,void*,size_t*)); F(I,clGetDeviceInfo,(H,U,size_t,void*,size_t*));
F(H,clCreateContext,(const P*,U,const H*,void*,void*,I*)); F(H,clCreateContextFromType,(const P*,uint64_t,void*,void*,I*)); F(I,clReleaseContext,(H)); F(H,clCreateCommandQueue,(H,H,uint64_t,I*)); F(I,clReleaseCommandQueue,(H));
F(H,clCreateFromGLTexture,(H,uint64_t,GLenum,GLint,GLuint,I*)); F(H,clCreateFromGLBuffer,(H,uint64_t,GLuint,I*)); F(H,clCreateFromGLRenderbuffer,(H,uint64_t,GLuint,I*));
F(I,clEnqueueAcquireGLObjects,(H,U,const H*,U,const H*,H*)); F(I,clEnqueueReleaseGLObjects,(H,U,const H*,U,const H*,H*));
F(I,clEnqueueWriteImage,(H,H,U,const size_t*,const size_t*,size_t,size_t,const void*,U,const H*,H*)); F(I,clEnqueueReadImage,(H,H,U,const size_t*,const size_t*,size_t,size_t,void*,U,const H*,H*));
F(I,clEnqueueWriteBuffer,(H,H,U,size_t,size_t,const void*,U,const H*,H*)); F(I,clEnqueueReadBuffer,(H,H,U,size_t,size_t,void*,U,const H*,H*));
F(I,clFinish,(H)); F(I,clReleaseMemObject,(H)); F(I,clGetGLObjectInfo,(H,U*,GLuint*)); F(I,clGetGLTextureInfo,(H,U,size_t,void*,size_t*)); F(H,clGetExtensionFunctionAddressForPlatform,(H,const char*)); F(I,clGetImageInfo,(H,U,size_t,void*,size_t*)); F(I,clWaitForEvents,(U,const H*));
typedef I (WINAPI *info_t)(const P*,U,size_t,void*,size_t*);
typedef HGLRC (WINAPI *cca_t)(HDC,HGLRC,const int*);
#define GF(t,n) static t n
GF(PFNGLGENBUFFERSPROC,glGenBuffers_);GF(PFNGLBINDBUFFERPROC,glBindBuffer_);GF(PFNGLBUFFERDATAPROC,glBufferData_);GF(PFNGLGETBUFFERSUBDATAPROC,glGetBufferSubData_);
GF(PFNGLGENRENDERBUFFERSPROC,glGenRenderbuffers_);GF(PFNGLBINDRENDERBUFFERPROC,glBindRenderbuffer_);GF(PFNGLRENDERBUFFERSTORAGEPROC,glRenderbufferStorage_);
GF(PFNGLGENFRAMEBUFFERSPROC,glGenFramebuffers_);GF(PFNGLBINDFRAMEBUFFERPROC,glBindFramebuffer_);GF(PFNGLFRAMEBUFFERRENDERBUFFERPROC,glFramebufferRenderbuffer_);GF(PFNGLTEXIMAGE3DPROC,glTexImage3D_);
static int fails, checks; static H q,c; static unsigned seed=1;
static void ck(int ok,const char *w){checks++; if(!ok){fails++;printf("  FAIL %s\n",w);}}
static void fill(unsigned char*p,size_t n,int kind){for(size_t i=0;i<n;i++){seed=seed*1103515245+12345;p[i]=seed>>16;}
 if(kind==1)for(size_t i=1;i<n;i+=2)p[i]=0x30|(p[i]&7); /* half floats, finite */ if(kind==2)for(size_t i=0;i+3<n;i+=4){float f=(seed>>8)*0.001f+i;memcpy(p+i,&f,4);}
 if(kind==3)for(size_t i=0;i<n;i++)if(p[i]==0x80)p[i]=1; if(kind==4)for(size_t i=0;i+1<n;i+=2)if(p[i+1]==0x80)p[i+1]=1;}
static void texture(GLenum target,GLint ifmt,GLenum f,GLenum t,int bpp,int w,int h,int d,int kind,const char*name)
{
    size_t n=(size_t)w*h*d*bpp; unsigned char*a=malloc(n),*b=malloc(n); GLuint x; I e=99; size_t o[3]={0},g[3]={w,h,d}; char s[200]; GLenum bt=target>=0x8515&&target<=0x851a?0x8513:target;
    glGetError(); fill(a,n,kind); glGenTextures(1,&x); glBindTexture(bt,x); glTexParameteri(bt,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    if(target==GL_TEXTURE_1D)glTexImage1D(target,0,ifmt,w,0,f,t,a); else if(target==GL_TEXTURE_3D||target==GL_TEXTURE_2D_ARRAY)glTexImage3D_(target,0,ifmt,w,h,d,0,f,t,a);
    else if(bt==0x8513){for(int i=0;i<6;i++)glTexImage2D(0x8515+i,0,ifmt,w,h,0,f,t,target==0x8515+i?a:0);} else glTexImage2D(target,0,ifmt,w,h,0,f,t,a);
    sprintf(s,"%s gl upload",name); ck(!glGetError(),s);
    H m=clCreateFromGLTexture(c,1,target,0,x,&e); sprintf(s,"%s create err %d",name,e); ck(m&&!e,s); if(!m)goto out;
    e=clEnqueueAcquireGLObjects(q,1,&m,0,0,0); memset(b,0,n); e|=clEnqueueReadImage(q,m,1,o,g,0,0,b,0,0,0); sprintf(s,"%s CL reads GL (%d)",name,e); ck(!e&&!memcmp(a,b,n),s);
    fill(a,n,kind); H ev=0; e=clEnqueueWriteImage(q,m,0,o,g,0,0,a,0,0,&ev); e|=clEnqueueReleaseGLObjects(q,1,&m,1,&ev,0); memset(b,0,n);
    glBindTexture(bt,x); glPixelStorei(GL_PACK_ALIGNMENT,1); glGetTexImage(target,0,f,t,b); sprintf(s,"%s GL reads CL (%d)",name,e); ck(!e&&!memcmp(a,b,n),s);
    U ty=0;GLuint nm=0; GLenum tt=0; size_t z=0; clGetGLObjectInfo(m,&ty,&nm); clGetGLTextureInfo(m,0x2004,4,&tt,&z); sprintf(s,"%s info type %x target %x size %d",name,ty,tt,(int)z); ck(nm==x&&tt==target&&z==4&&ty,s);
    ck(!clReleaseMemObject(m),"release mem");
out: glDeleteTextures(1,&x); free(a); free(b);
}
static int threads(void){int n=0;HANDLE h=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);THREADENTRY32 t={sizeof t};if(Thread32First(h,&t))do n+=t.th32OwnerProcessID==GetCurrentProcessId();while(Thread32Next(h,&t));CloseHandle(h);return n;}
static HDC mkdc(void){HWND w=CreateWindowA("STATIC","clgl2",WS_POPUP,0,0,64,64,0,0,0,0);HDC dc=GetDC(w);PIXELFORMATDESCRIPTOR pf={sizeof(pf),1,PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER,PFD_TYPE_RGBA,32};SetPixelFormat(dc,ChoosePixelFormat(dc,&pf),&pf);return dc;}
struct th{HGLRC rc;H mem;GLuint tex;unsigned char*data;int ok,noctx;};
static DWORD WINAPI other(void*p){struct th*t=p; HDC dc=0; if(!t->noctx){dc=mkdc();wglMakeCurrent(dc,t->rc);} size_t o[3]={0},g[3]={64,64,1}; unsigned char b[64*64*4];
 I e=clEnqueueAcquireGLObjects(q,1,&t->mem,0,0,0); e|=clEnqueueReadImage(q,t->mem,1,o,g,0,0,b,0,0,0); t->ok=!e&&!memcmp(b,t->data,sizeof b); for(int i=0;i<sizeof b;i++)b[i]=t->data[i]^=0x5a; e=clEnqueueWriteImage(q,t->mem,1,o,g,0,0,b,0,0,0); e|=clEnqueueReleaseGLObjects(q,1,&t->mem,0,0,0); t->ok&=!e; if(dc)wglMakeCurrent(0,0); return 0;}
int main(int argc,char**argv)
{
    HMODULE m=LoadLibraryA("opencl.dll"); H pl[8],d,ds[4]; U n=0,np=0; I e; char s[16384];
#define G(x) if(!(*(FARPROC*)&x=GetProcAddress(m,#x))) printf("missing %s\n",#x)
    G(clGetPlatformIDs);G(clGetDeviceIDs);G(clGetPlatformInfo);G(clGetDeviceInfo);G(clCreateContext);G(clCreateContextFromType);G(clReleaseContext);G(clCreateCommandQueue);G(clReleaseCommandQueue);G(clCreateFromGLTexture);G(clCreateFromGLBuffer);G(clCreateFromGLRenderbuffer);
    G(clEnqueueAcquireGLObjects);G(clEnqueueReleaseGLObjects);G(clEnqueueWriteImage);G(clEnqueueReadImage);G(clEnqueueWriteBuffer);G(clEnqueueReadBuffer);G(clFinish);G(clReleaseMemObject);G(clGetGLObjectInfo);G(clGetGLTextureInfo);G(clGetExtensionFunctionAddressForPlatform);G(clGetImageInfo);G(clWaitForEvents);
    HDC dc=mkdc(); HGLRC rc=wglCreateContext(dc); wglMakeCurrent(dc,rc); cca_t cca=(void*)wglGetProcAddress("wglCreateContextAttribsARB");
#define L(x) x##_=(void*)wglGetProcAddress(#x)
    L(glGenBuffers);L(glBindBuffer);L(glBufferData);L(glGetBufferSubData);L(glGenRenderbuffers);L(glBindRenderbuffer);L(glRenderbufferStorage);L(glGenFramebuffers);L(glBindFramebuffer);L(glFramebufferRenderbuffer);L(glTexImage3D);
    printf("%d-bit GL %s\n",(int)sizeof(void*)*8,glGetString(GL_RENDERER)); clGetPlatformIDs(8,pl,&np); if(clGetDeviceIDs(pl[0],4,1,&d,&n)||!n){printf("no GPU device\n");return 2;}
    s[0]=0; clGetDeviceInfo(d,0x1030,sizeof s,s,0); printf("gl_sharing listed: %d\n",!!strstr(s,"cl_khr_gl_sharing"));
    P b[]={0x1084,(P)pl[0],0x2008,(P)rc,0x200b,(P)dc,0};
    info_t info=(info_t)clGetExtensionFunctionAddressForPlatform(pl[0],"clGetGLContextInfoKHR"); printf("clGetGLContextInfoKHR %s\n",info?"yes":"no");
    if(info){size_t z=0;e=info(b,0x2006,sizeof ds,ds,&z);ck(!e&&z==sizeof(H)&&ds[0]==d,"current device for GL context");}
    int t0=threads(); c=clCreateContext(b,1,&d,0,0,&e); printf("shared context %s err %d\n",c?"ok":"NULL",e); if(!c){printf("RESULT no sharing\n");return 1;}
    ck(wglGetCurrentContext()==rc&&wglGetCurrentDC()==dc,"current context untouched"); q=clCreateCommandQueue(c,d,0,&e);
    struct{GLint i;GLenum f,t;int b,k;const char*n;}fm[]={{GL_RGBA8,GL_RGBA,GL_UNSIGNED_BYTE,4,0,"RGBA8"},{GL_RGBA,GL_BGRA,GL_UNSIGNED_BYTE,4,0,0},{GL_RGBA16,GL_RGBA,GL_UNSIGNED_SHORT,8,0,"RGBA16"},{GL_RGBA16F,GL_RGBA,GL_HALF_FLOAT,8,1,"RGBA16F"},{GL_RGBA32F,GL_RGBA,GL_FLOAT,16,2,"RGBA32F"},{GL_RGBA8UI,GL_RGBA_INTEGER,GL_UNSIGNED_BYTE,4,0,"RGBA8UI"},{GL_RGBA16I,GL_RGBA_INTEGER,GL_SHORT,8,0,"RGBA16I"},{GL_RGBA32UI,GL_RGBA_INTEGER,GL_UNSIGNED_INT,16,0,"RGBA32UI"},{GL_RGBA8_SNORM,GL_RGBA,GL_BYTE,4,3,"RGBA8_SNORM"},{GL_R8,GL_RED,GL_UNSIGNED_BYTE,1,0,"R8"},{GL_R16,GL_RED,GL_UNSIGNED_SHORT,2,0,"R16"},{GL_R16F,GL_RED,GL_HALF_FLOAT,2,1,"R16F"},{GL_R32F,GL_RED,GL_FLOAT,4,2,"R32F"},{GL_RG8,GL_RG,GL_UNSIGNED_BYTE,2,0,"RG8"},{GL_RG16F,GL_RG,GL_HALF_FLOAT,4,1,"RG16F"},{GL_RG32F,GL_RG,GL_FLOAT,8,2,"RG32F"}};
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    for(int i=0;i<sizeof fm/sizeof*fm;i++) if(fm[i].n) texture(GL_TEXTURE_2D,fm[i].i,fm[i].f,fm[i].t,fm[i].b,61,37,1,fm[i].k,fm[i].n);
    texture(GL_TEXTURE_2D,GL_RGBA,GL_RGBA,GL_UNSIGNED_BYTE,4,33,17,1,0,"unsized RGBA"); texture(0x84f5,GL_RGBA8,GL_RGBA,GL_UNSIGNED_BYTE,4,33,17,1,0,"RECTANGLE"); texture(GL_TEXTURE_3D,GL_RGBA8,GL_RGBA,GL_UNSIGNED_BYTE,4,9,7,5,0,"3D");
    texture(GL_TEXTURE_2D_ARRAY,GL_RGBA16F,GL_RGBA,GL_HALF_FLOAT,8,9,7,5,1,"2D_ARRAY"); texture(GL_TEXTURE_1D,GL_RGBA8,GL_RGBA,GL_UNSIGNED_BYTE,4,99,1,1,0,"1D"); texture(0x8518,GL_RGBA8,GL_RGBA,GL_UNSIGNED_BYTE,4,16,16,1,0,"cube face");
    { /* buffer */ unsigned char a[10007],r[10007]; GLuint x; fill(a,sizeof a,0); glGenBuffers_(1,&x); glBindBuffer_(GL_ARRAY_BUFFER,x); glBufferData_(GL_ARRAY_BUFFER,sizeof a,a,GL_DYNAMIC_DRAW); H mb=clCreateFromGLBuffer(c,1,x,&e); ck(mb&&!e,"buffer create");
      if(mb){H ev=0; e=clEnqueueAcquireGLObjects(q,1,&mb,0,0,&ev); ck(ev!=0,"acquire event"); e|=clEnqueueReadBuffer(q,mb,1,0,sizeof r,r,1,&ev,0); ck(!e&&!memcmp(a,r,sizeof a),"CL reads GL buffer"); fill(a,sizeof a,0); e=clEnqueueWriteBuffer(q,mb,1,0,sizeof a,a,0,0,0); e|=clEnqueueReleaseGLObjects(q,1,&mb,0,0,0); glGetBufferSubData_(GL_ARRAY_BUFFER,0,sizeof r,r); ck(!e&&!memcmp(a,r,sizeof a),"GL reads CL buffer");
        /* read only: release writes nothing back */ H ro=clCreateFromGLBuffer(c,4,x,&e); clEnqueueAcquireGLObjects(q,1,&ro,0,0,0); unsigned char z=7; clEnqueueWriteBuffer(q,ro,1,0,1,&z,0,0,0); clEnqueueReleaseGLObjects(q,1,&ro,0,0,0); glGetBufferSubData_(GL_ARRAY_BUFFER,0,sizeof r,r); ck(!memcmp(a,r,sizeof a),"read-only not written back"); clReleaseMemObject(ro); clReleaseMemObject(mb);} }
    for(int k=0;k<2;k++){ /* renderbuffer */ int bpp=k?8:4; GLenum ty=k?GL_HALF_FLOAT:GL_UNSIGNED_BYTE; unsigned char a[64*32*8],r[64*32*8]; GLuint x,fb; size_t o[3]={0},g[3]={64,32,1}; glGenRenderbuffers_(1,&x); glBindRenderbuffer_(GL_RENDERBUFFER,x); glRenderbufferStorage_(GL_RENDERBUFFER,k?GL_RGBA16F:GL_RGBA8,64,32); glGenFramebuffers_(1,&fb); glBindFramebuffer_(GL_FRAMEBUFFER,fb); glFramebufferRenderbuffer_(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,x); glClearColor(1,0,0.5,1); glClear(GL_COLOR_BUFFER_BIT); glReadPixels(0,0,64,32,GL_RGBA,ty,a);
      H mb=clCreateFromGLRenderbuffer(c,1,x,&e); ck(mb&&!e,"renderbuffer create"); if(mb){e=clEnqueueAcquireGLObjects(q,1,&mb,0,0,0); e|=clEnqueueReadImage(q,mb,1,o,g,0,0,r,0,0,0); ck(!e&&!memcmp(a,r,64*32*bpp),"CL reads renderbuffer"); fill(a,64*32*bpp,k); e=clEnqueueWriteImage(q,mb,1,o,g,0,0,a,0,0,0); e|=clEnqueueReleaseGLObjects(q,1,&mb,0,0,0); glReadPixels(0,0,64,32,GL_RGBA,ty,r); ck(!e&&!memcmp(a,r,64*32*bpp),"GL reads CL renderbuffer"); clReleaseMemObject(mb);} GLint cur=0; glGetIntegerv(0x8CA6,&cur); ck(cur==fb,"FBO binding untouched"); glBindFramebuffer_(GL_FRAMEBUFFER,0);}
    { /* other threads */ static unsigned char a[64*64*4],r[64*64*4]; GLuint x; fill(a,sizeof a,0); glGenTextures(1,&x); glBindTexture(GL_TEXTURE_2D,x); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST); glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,64,64,0,GL_RGBA,GL_UNSIGNED_BYTE,a); H mt=clCreateFromGLTexture(c,1,GL_TEXTURE_2D,0,x,&e); glFinish();
      HGLRC rc2=cca(dc,rc,0); for(int k=0;k<2;k++){struct th t={rc2,mt,x,a,0,k}; HANDLE h=CreateThread(0,0,other,&t,0,0); WaitForSingleObject(h,20000); ck(t.ok,k?"thread without a GL context":"thread with a shared GL context"); glBindTexture(GL_TEXTURE_2D,x); glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,r); ck(!memcmp(a,r,sizeof a),"  its result in GL");}
      glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,128,128,0,GL_RGBA,GL_UNSIGNED_BYTE,0); e=clEnqueueAcquireGLObjects(q,1,&mt,0,0,0); ck(e==-60,"changed texture refused"); clReleaseMemObject(mt); }
    { /* errors */ H x=clCreateFromGLTexture(c,1,GL_TEXTURE_2D,0,99999,&e); ck(!x&&e==-60,"unknown texture"); P z[]={0x1084,(P)pl[0],0x2008,(P)0x1234,0x200b,(P)dc,0}; H y=clCreateContext(z,1,&d,0,0,&e); printf("bad HGLRC: err %d\n",e); ck(!y&&e==-1000,"bad HGLRC refused"); z[3]=0; y=clCreateContext(z,1,&d,0,0,&e); ck(y&&!e,"GL context 0 = no sharing"); if(y)clReleaseContext(y); }
    { /* speed */ int w=3840,h=2160; unsigned char*a=malloc(w*h*8); fill(a,w*h*8,1); for(int k=0;k<2;k++){ GLuint x; glGenTextures(1,&x); glBindTexture(GL_TEXTURE_2D,x); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST); glTexImage2D(GL_TEXTURE_2D,0,k?GL_RGBA16F:GL_RGBA8,w,h,0,GL_RGBA,k?GL_HALF_FLOAT:GL_UNSIGNED_BYTE,a); H mt=clCreateFromGLTexture(c,2,GL_TEXTURE_2D,0,x,&e); LARGE_INTEGER f,t1,t2,t3; double A=0,R=0; QueryPerformanceFrequency(&f); clEnqueueAcquireGLObjects(q,1,&mt,0,0,0);clEnqueueReleaseGLObjects(q,1,&mt,0,0,0); for(int i=0;i<20;i++){QueryPerformanceCounter(&t1);clEnqueueAcquireGLObjects(q,1,&mt,0,0,0);QueryPerformanceCounter(&t2);clEnqueueReleaseGLObjects(q,1,&mt,0,0,0);QueryPerformanceCounter(&t3);A+=t2.QuadPart-t1.QuadPart;R+=t3.QuadPart-t2.QuadPart;} printf("3840x2160 %s: acquire %.1f ms, release %.1f ms\n",k?"RGBA16F":"RGBA8",A/20*1000/f.QuadPart,R/20*1000/f.QuadPart); clReleaseMemObject(mt); glDeleteTextures(1,&x);} free(a);}
    clReleaseCommandQueue(q); clReleaseContext(c); for(int i=0;i<30;i++){H y=clCreateContext(b,1,&d,0,0,&e); ck(y!=0,"repeat create"); if(y)clReleaseContext(y);} Sleep(500); int t1=threads(); printf("threads before %d, after 31 contexts %d\n",t0,t1); ck(t1<t0+20,"threads freed");
    e=0; P ft[]={0x1084,(P)pl[0],0x2008,(P)rc,0x200b,(P)dc,0}; H y=clCreateContextFromType(ft,4,0,0,&e); ck(y&&!e,"FromType"); if(y)clReleaseContext(y); ck(!glGetError(),"no GL error left");
    printf("RESULT %d checks, %d failed\n",checks,fails); return fails;
}
