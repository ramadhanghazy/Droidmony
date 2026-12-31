// Samsung Exynos Xclipse GPUs (940/950/960, and 920/530/540/550) use Samsung's sgpu DRM kernel driver,
// which reports itself as "amdgpu" on a /dev/dri/renderD* node (separate from exynos-drmdpu's display node).
// Mesa's RADV driver (radv-xclipse) drives it directly through that render node.
#pragma once
#include <fcntl.h>
#include <sched.h>
#include <stdint.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
struct XcDrmVersion { int major,minor,patchlevel; unsigned long name_len; char*name; unsigned long date_len; char*date; unsigned long desc_len; char*desc; };
static bool xc_is_amdgpu(int fd){ char name[32]={}; XcDrmVersion v={}; v.name_len=sizeof(name)-1; v.name=name; if(ioctl(fd,_IOWR('d',0x00,XcDrmVersion),&v)<0)return false; return !strcmp(name,"amdgpu"); }
static int xc_open(char*out=nullptr,size_t cap=0){ static const char*const nodes[]={"/dev/dri/renderD128","/dev/dri/renderD129","/dev/dri/renderD130","/dev/dri/renderD131",nullptr};
  for(int i=0;nodes[i];i++){ int fd=open(nodes[i],O_RDWR|O_CLOEXEC); if(fd<0)continue; if(xc_is_amdgpu(fd)){ if(out&&cap){ size_t n=strlen(nodes[i]); if(n>=cap)n=cap-1; memcpy(out,nodes[i],n); out[n]=0; } return fd; } close(fd); }
  return -1; }
static bool xc_present(){ int fd=xc_open(); if(fd<0)return false; close(fd); return true; }
// Cross-process per-buffer scanout sync table shared between composer_host and Vulkan clients (render_service, apps).
// Exynos Android exposes no kernel sw_sync or KCPU queue, so composer_host publishes busy dma-buf inodes and D_DONE
// progress in a 4KB MAP_SHARED page under /dev/shm and wakes waiters with a shared (non-private) futex.
#define XC_SYNC_PATH "/dev/shm/msh_xclipse_sync"
#define XC_SYNC_MAGIC 0x58435359u
struct XcSync {
  uint32_t magic;
  uint32_t ver;
  uint32_t wake;
  uint32_t pad;
  uint64_t done;
  struct { uint64_t ino, seq; } busy[32];
};
static XcSync* xc_sync_map(bool create){
  int fd=open(XC_SYNC_PATH,create?(O_CREAT|O_RDWR|O_CLOEXEC):(O_RDWR|O_CLOEXEC),0666);
  if(fd<0)return nullptr;
  if(create){ if(ftruncate(fd,4096)<0){ close(fd); return nullptr; } }
  void*p=mmap(nullptr,4096,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
  close(fd);
  if(p==MAP_FAILED)return nullptr;
  auto*s=(XcSync*)p;
  if(create){ memset(s,0,sizeof(*s)); __atomic_store_n(&s->magic,XC_SYNC_MAGIC,__ATOMIC_RELEASE); }
  return s;
}
static inline void xc_sync_signal(XcSync*s,uint64_t seq){
  if(!s)return;
  uint64_t cur=__atomic_load_n(&s->done,__ATOMIC_RELAXED);
  if(seq>cur){
    __atomic_store_n(&s->done,seq,__ATOMIC_RELEASE);
    __atomic_add_fetch(&s->wake,1,__ATOMIC_RELEASE);
    syscall(SYS_futex,&s->wake,1 /*FUTEX_WAKE*/,0x7fffffff,nullptr,nullptr,0);
  }
}
static inline uint64_t xc_sync_need(const XcSync*s,uint64_t ino){
  if(!s||!ino||__atomic_load_n(&s->magic,__ATOMIC_ACQUIRE)!=XC_SYNC_MAGIC)return 0;
  for(int tries=0;tries<8;tries++){
    uint32_t v1=__atomic_load_n(&s->ver,__ATOMIC_ACQUIRE);
    if(v1&1){ sched_yield(); continue; }
    uint64_t need=0;
    for(int i=0;i<32;i++)if(s->busy[i].ino==ino){ need=s->busy[i].seq; break; }
    uint32_t v2=__atomic_load_n(&s->ver,__ATOMIC_ACQUIRE);
    if(v1==v2)return need;
  }
  return 0;
}
static inline bool xc_sync_wait(XcSync*s,uint64_t ino,uint64_t*out_need=nullptr,uint64_t*out_done=nullptr){
  uint64_t need=xc_sync_need(s,ino);
  if(!need)return false;
  uint64_t d=__atomic_load_n(&s->done,__ATOMIC_ACQUIRE);
  if(d>=need)return false;
  if(out_need)*out_need=need;
  if(out_done)*out_done=d;
  timespec start; clock_gettime(CLOCK_MONOTONIC,&start);
  while(__atomic_load_n(&s->done,__ATOMIC_ACQUIRE)<need){
    uint32_t w=__atomic_load_n(&s->wake,__ATOMIC_ACQUIRE);
    if(__atomic_load_n(&s->done,__ATOMIC_ACQUIRE)>=need)break;
    timespec now_t; clock_gettime(CLOCK_MONOTONIC,&now_t);
    long elapsed_ns=(now_t.tv_sec-start.tv_sec)*1000000000L+(now_t.tv_nsec-start.tv_nsec);
    if(elapsed_ns>=50000000L)break;
    long rem=50000000L-elapsed_ns;
    timespec ts={0,rem};
    syscall(SYS_futex,&s->wake,0 /*FUTEX_WAIT*/,w,&ts,nullptr,0);
  }
  return true;
}
