// Samsung Exynos Xclipse GPUs (940/950/960, and 920/530/540/550) use Samsung's sgpu DRM kernel driver,
// which reports itself as "amdgpu" on a /dev/dri/renderD* node (separate from exynos-drmdpu's display node).
// Mesa's RADV driver (radv-xclipse) drives it directly through that render node.
#pragma once
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
struct XcDrmVersion { int major,minor,patchlevel; unsigned long name_len; char*name; unsigned long date_len; char*date; unsigned long desc_len; char*desc; };
static bool xc_is_amdgpu(int fd){ char name[32]={}; XcDrmVersion v={}; v.name_len=sizeof(name)-1; v.name=name; if(ioctl(fd,_IOWR('d',0x00,XcDrmVersion),&v)<0)return false; return !strcmp(name,"amdgpu"); }
static int xc_open(char*out=nullptr,size_t cap=0){ static const char*const nodes[]={"/dev/dri/renderD128","/dev/dri/renderD129","/dev/dri/renderD130","/dev/dri/renderD131",nullptr};
  for(int i=0;nodes[i];i++){ int fd=open(nodes[i],O_RDWR|O_CLOEXEC); if(fd<0)continue; if(xc_is_amdgpu(fd)){ if(out&&cap){ size_t n=strlen(nodes[i]); if(n>=cap)n=cap-1; memcpy(out,nodes[i],n); out[n]=0; } return fd; } close(fd); }
  return -1; }
static bool xc_present(){ int fd=xc_open(); if(fd<0)return false; close(fd); return true; }
