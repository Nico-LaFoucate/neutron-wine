/* hideext: a Vulkan driver (ICD) in front of a real one that hides extensions, to test what a program gets on a driver that lacks them.
   HIDE_ICD = path of the real driver library, HIDE_EXT = comma list of extensions. Creating an instance or a device with a
   hidden extension fails with VK_ERROR_EXTENSION_NOT_PRESENT, as on a real driver. Prints what was asked for on stderr.
   gcc -shared -fPIC -O2 -o hideext.so hideext.c -ldl ; use it with a json file in VK_DRIVER_FILES. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>
static void *lib; static PFN_vkVoidFunction (*gipa)(VkInstance, const char *); static PFN_vkEnumerateDeviceExtensionProperties real_dev;
static void init(void){ if(!lib){ lib=dlopen(getenv("HIDE_ICD"),RTLD_NOW|RTLD_LOCAL); if(!lib){fprintf(stderr,"hideext: %s\n",dlerror());abort();} gipa=dlsym(lib,"vk_icdGetInstanceProcAddr"); } }
static int hidden(const char *n){ const char *h=getenv("HIDE_EXT"),*p=h; size_t l=strlen(n); while(p&&(p=strstr(p,n))){ if((p==h||p[-1]==',')&&(p[l]==0||p[l]==',')) return 1; p+=l; } return 0; }
static VkResult filter(VkResult r,uint32_t cnt,VkExtensionProperties *all,uint32_t *n,VkExtensionProperties *out){
 uint32_t k=0; if(r<0){free(all);return r;} for(uint32_t i=0;i<cnt;i++) if(!hidden(all[i].extensionName)) all[k++]=all[i];
 if(!out) *n=k; else { r=*n<k?VK_INCOMPLETE:VK_SUCCESS; if(*n>k)*n=k; memcpy(out,all,*n*sizeof(*all)); } free(all); return r; }
static VkResult VKAPI_CALL eiep(const char *layer,uint32_t *n,VkExtensionProperties *out){ uint32_t c=0; PFN_vkEnumerateInstanceExtensionProperties f=(void*)gipa(0,"vkEnumerateInstanceExtensionProperties");
 f(layer,&c,0); VkExtensionProperties *a=calloc(c+1,sizeof(*a)); return filter(f(layer,&c,a),c,a,n,out); }
static VkResult VKAPI_CALL edep(VkPhysicalDevice pd,const char *layer,uint32_t *n,VkExtensionProperties *out){ uint32_t c=0;
 real_dev(pd,layer,&c,0); VkExtensionProperties *a=calloc(c+1,sizeof(*a)); return filter(real_dev(pd,layer,&c,a),c,a,n,out); }
static int check(const char *w,uint32_t n,const char *const *e){ int bad=0; for(uint32_t i=0;i<n;i++) if(hidden(e[i])) bad=1; fprintf(stderr,"hideext: %s with",w); for(uint32_t i=0;i<n;i++) fprintf(stderr," %s",e[i]); fprintf(stderr,"%s\n",bad?" REFUSED":" ok"); return bad; }
static VkResult VKAPI_CALL ci(const VkInstanceCreateInfo *i,const VkAllocationCallbacks *a,VkInstance *o){ if(check("instance",i->enabledExtensionCount,i->ppEnabledExtensionNames)) return VK_ERROR_EXTENSION_NOT_PRESENT;
 VkResult r=((PFN_vkCreateInstance)gipa(0,"vkCreateInstance"))(i,a,o); if(!r) real_dev=(void*)gipa(*o,"vkEnumerateDeviceExtensionProperties"); return r; }
static PFN_vkCreateDevice real_cd;
static VkResult VKAPI_CALL cd(VkPhysicalDevice p,const VkDeviceCreateInfo *i,const VkAllocationCallbacks *a,VkDevice *o){ return check("device",i->enabledExtensionCount,i->ppEnabledExtensionNames)?VK_ERROR_EXTENSION_NOT_PRESENT:real_cd(p,i,a,o); }
__attribute__((visibility("default"))) PFN_vkVoidFunction vk_icdGetInstanceProcAddr(VkInstance in,const char *n){ init();
 if(!strcmp(n,"vkEnumerateInstanceExtensionProperties")) return (void*)eiep; if(!strcmp(n,"vkCreateInstance")) return (void*)ci;
 if(!strcmp(n,"vkEnumerateDeviceExtensionProperties")) return (void*)edep; if(!strcmp(n,"vkCreateDevice")){ real_cd=(void*)gipa(in,n); return (void*)cd; }
 return gipa(in,n); }
__attribute__((visibility("default"))) PFN_vkVoidFunction vk_icdGetPhysicalDeviceProcAddr(VkInstance in,const char *n){ init(); if(!strcmp(n,"vkEnumerateDeviceExtensionProperties")) return (void*)edep; if(!strcmp(n,"vkCreateDevice")){ real_cd=(void*)gipa(in,n); return (void*)cd; }
 PFN_vkVoidFunction (*f)(VkInstance,const char*)=dlsym(lib,"vk_icdGetPhysicalDeviceProcAddr"); return f?f(in,n):0; }
__attribute__((visibility("default"))) VkResult vk_icdNegotiateLoaderICDInterfaceVersion(uint32_t *v){ init(); VkResult (*f)(uint32_t*)=dlsym(lib,"vk_icdNegotiateLoaderICDInterfaceVersion"); return f(v); }
