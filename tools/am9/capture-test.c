// SPDX-License-Identifier: GPL-2.0-only
// Host simulator. Compile against am9_capture.h stripped of kernel includes.
// Check destination geometry and ownership without emulating GE2D filtering.
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <stdio.h>
#include <sys/ioctl.h>
typedef uint32_t u32, __u32;
typedef uint64_t __u64;
typedef unsigned char u8;
#define U32_MAX UINT32_MAX
#define ALIGN(x,n) (((x)+(n)-1)&~((n)-1))
#define PAGE_SHIFT 12
#define PAGE_ALIGN(n) (((n)+4095)&~4095)
#define IS_ERR_OR_NULL(p) (!(p))
#define capable(c) authorized
#define kzalloc(n,f) calloc(1,n)
#define kfree free
#define codec_mm_alloc_for_dma(owner,n,a,f) ((unsigned long)malloc((size_t)(n)<<PAGE_SHIFT))
#define codec_mm_free_for_dma(owner,a) free((void*)(a))
#define codec_mm_vmap(p,n) ((u8*)(p))
#define codec_mm_unmap_phyaddr(p) ((void)0)
#define codec_mm_dma_flush(p,n,d) ((void)0)
#define module_param_named(name,value,type,perm)
#define pr_info_once(...) ((void)0)
#define pr_warn(...) ((void)0)
#define __user
#define u64_to_user_ptr(p) ((void*)(uintptr_t)(p))
#define copy_to_user(p,s,n) (memcpy(p,s,n),0)
#define copy_from_user copy_to_user
#define create_ge2d_work_queue() calloc(1,sizeof(struct ge2d_context_s))
#define destroy_ge2d_work_queue free
#define canvas_pool_map_alloc_canvas(owner) (++allocated)
#define canvas_pool_map_free_canvas(i) (--allocated)
#define canvas_config_config(i,src) (can[i]=*(src))
#define canvas_read(i,d) (*(d)=can[i])
#define canvas_config(i,a,w,h,x,y) (can[i]=(struct canvas_s){{a},w,h,0})
#define canvas_config_s canvas_s
enum {GE2D_FORMAT_S8_Y=1,GE2D_FORMAT_S8_CB,GE2D_FORMAT_S8_CR,GE2D_FORMAT_M24_NV12,
      GE2D_FORMAT_M24_NV21,GE2D_FORMAT_M24_YUV420,GE2D_LITTLE_ENDIAN=128,
      CANVAS_TYPE_INVALID, VIDTYPE_MVC=16, VIDTYPE_VIU_NV12=128,VIDTYPE_VIU_NV21=32768,
      VIDTYPE_COMPRESS=0x100000,VIDTYPE_INTERLACE=1,VIDTYPE_VIU_422=2,VIDTYPE_VIU_444=4,
      VFRAME_FLAG_VIDEO_SECURE=0x20000,BITDEPTH_MASK=0x333};
static int allocated, authorized=1;
struct vivi_fh {struct am9_capture *am9;};
struct canvas_s {union {unsigned long addr, phy_addr;};u32 width,height,endian;};
static struct canvas_s can[256];
struct vframe_s {
 struct canvas_s canvas0_config[3], canvas1_config[3];
 u32 plane_num,canvas0Addr,canvas1Addr,width,height,type,mem_sec,flag,bitdepth;
};
struct config_para_ex_s {
 struct {u32 canvas_index,format,mem_type,width,height;} src_para,src2_para,dst_para;
 struct {unsigned long addr;u32 w,h;} src_planes[3],dst_planes[3];
};
struct ge2d_context_s {struct config_para_ex_s *cfg;};
static bool reject_direct;
static unsigned direct_blits;
static int ge2d_context_config_ex(struct ge2d_context_s *ctx,struct config_para_ex_s *c)
{
 if(reject_direct && (c->src_para.format&127)==GE2D_FORMAT_S8_Y) return -1;
 ctx->cfg=c;return 0;
}
static void stretchblt_noalpha(struct ge2d_context_s *ctx,int sx,int sy,int sw,int sh,
                             int x,int y,int w,int h)
{
 struct config_para_ex_s *c=ctx->cfg;
 int stride=c->dst_para.width;
 assert(!sx && !sy && !y && sw<=1920 && sh<=2160 && x+w<=stride);
 int value=c->src_planes[0].addr+(c->dst_para.format&127);
 if((c->src_para.format&127)==GE2D_FORMAT_S8_Y){
   assert((c->dst_para.format&127)==GE2D_FORMAT_S8_Y && sw==w && sh==h);
   assert(c->src_para.width==(u32)w && c->src_para.height==(u32)h);
   ++direct_blits;
 }
 for(int j=0;j<h;++j) memset((u8*)c->dst_planes[0].addr+j*stride+x,value,w);
}
#include <fcntl.h>
#define ARRAY_SIZE(x) (sizeof(x)/sizeof(*(x)))
#define IS_ERR(p) (!(p))
struct dma_heap { int dummy; };
struct dma_buf { int refs; size_t size; void* data; };
struct dma_buf_map { void* vaddr; };
struct sg_table { int nents,orig_nents; struct dma_buf *sgl; };
struct dma_buf_attachment { struct sg_table sg; };
static struct dma_heap heap;
static int segments=1;
static bool busy=false;
static struct dma_buf* allocbuf(size_t n){
 struct dma_buf* b=calloc(1,sizeof(*b));
 b->size=n;b->refs=1;b->data=malloc(n);return b;
}
static void dma_buf_put(struct dma_buf* b){if(!--b->refs){free(b->data);free(b);}}
static struct dma_buf_attachment* attachbuf(struct dma_buf* b){
 struct dma_buf_attachment* a=calloc(1,sizeof(*a));
 a->sg=(struct sg_table){segments,segments,b};
 return a;
}
#define dma_heap_find(n) (&heap)
#define dma_heap_put(h) ((void)0)
#define dma_heap_buffer_alloc(h,n,f,x) allocbuf(n)
#define dma_buf_vmap(b,m) (((m)->vaddr=(b)->data),0)
#define dma_buf_vunmap(b,m) ((void)0)
#define dma_buf_attach(b,d) attachbuf(b)
#define dma_buf_detach(b,a) free(a)
#define dma_buf_map_attachment(a,d) (&(a)->sg)
#define dma_buf_unmap_attachment(a,t,d) ((void)0)
#define sg_dma_len(p) ((p)->size)
#define sg_phys(p) ((unsigned long)(p)->data)
#define sg_dma_address(p) sg_phys(p)
#define file_count(f) (s->buf->refs)
#define dma_resv_test_signaled(r,a) (!busy)
#define get_dma_buf(b) (++(b)->refs)
#define dma_buf_fd(b,f) 42
#include "am9_capture.h"
int main(void)
{
 _Static_assert(sizeof(struct am9_request)==24,"ABI");
 struct vivi_fh fh={0};
 u8 *dst=malloc(AM9_BYTES);
 authorized=0;
 assert(am9_enable(&fh,false)==-EPERM);
 authorized=1;
 const int dims[][4]={{1920,2160,1920,2160},{1920,1080,1920,1080},{1808,1088,1800,1080},
                         {1800,1080,1800,1080},{1808,1088,1808,1088},{1920,1088,1920,1080}};
 for(unsigned k=0;k<sizeof(dims)/sizeof(*dims);k++)
 for(int views=1;views<=2;views++)for(int swap=0;swap<2;swap++){
   int w=dims[k][0],h=dims[k][1],vw=dims[k][2],vh=dims[k][3];
   if(h>1088 && views==2)continue;
   assert(am9_enable(&fh,swap)==0);
   struct am9_capture *a=fh.am9;
   struct vframe_s v={.width=w,.height=h,.plane_num=views==2?3:2,
      .type=views==2?VIDTYPE_MVC:VIDTYPE_VIU_NV21,.canvas0Addr=U32_MAX,.canvas1Addr=U32_MAX};
   for(int i=0;i<3;i++){
     v.canvas0_config[i]=(struct canvas_s){.addr=10+i,.width=1920,.height=2160};
     v.canvas1_config[i]=v.canvas0_config[i];v.canvas1_config[i].addr=20+i;
   }
   v.mem_sec=1;assert(am9_capture_frame(a,&v)==-EPERM);v.mem_sec=0;
   v.flag=VFRAME_FLAG_VIDEO_SECURE;assert(am9_capture_frame(a,&v)==-EPERM);v.flag=0;
   v.height=views==2?1090:2162;assert(am9_capture_frame(a,&v)==-ERANGE);v.height=h;
   v.type|=VIDTYPE_COMPRESS;assert(am9_capture_frame(a,&v)==-EOPNOTSUPP);v.type&=~VIDTYPE_COMPRESS;
   unsigned prior=direct_blits;
   // Exercise both the optimised and compatibility paths.
   reject_direct=views==2 && swap;
   a->status=am9_capture_frame(a,&v);assert(!a->status);
   assert(direct_blits-prior==(views==2 && !swap?6u:0u));
   assert(a->planar_failed==(views==2 && swap));
   reject_direct=false;
   struct am9_request r={1,vw,vh,views,(uintptr_t)dst};
   assert(am9_read(a,(unsigned long)&r)==-ESTALE);
   r.index=0;r.width=vw-32;
   assert(am9_read(a,(unsigned long)&r)==-ESTALE);
   r.width=vw;
   memset(dst,0xaa,AM9_BYTES);
   assert(!am9_read(a,(unsigned long)&r));
   assert(am9_read(a,(unsigned long)&r)==-EAGAIN);
   int pos=0;
   for(int plane=1;plane<=3;plane++){
     int scale=plane==1?1:2;
     for(int row=0;row<vh/scale;row++)for(int e=0;e<views;e++)
       for(int x=0;x<vw/scale;x++)assert(dst[pos++]==10+10*(e^(swap && views==2))+plane);
   }
   assert(pos==vw*vh*3*views/2);
   if(pos<AM9_BYTES)assert(dst[pos]==0xaa);
   a->status=am9_capture_frame(a,&v);
   struct am9_request req={0,vw,vh,views,0};
   assert(am9_export(a,(unsigned long)&req)==(vw==w?-EAGAIN:-ESTALE));
   if(vw==w){
     a->status=am9_capture_frame(a,&v);
     assert(!a->status && a->output);
     struct dma_buf* first=a->output->buf;
     assert(am9_export(a,(unsigned long)&req)==42);
     assert(req.height==(u32)h && req.width==(u32)ALIGN(w*views,16));
     assert(*(u8*)first->data==11+10*(swap && views==2));
     a->status=am9_capture_frame(a,&v);
     assert(a->output && a->output->buf!=first);
     dma_buf_put(first);
     a->status=am9_capture_frame(a,&v);
     assert(a->output && a->output->buf==first);
     assert(!am9_read(a,(unsigned long)&r));
     busy=true;
     segments=2;
     a->status=am9_capture_frame(a,&v);
     assert(!a->status && !a->output);
     assert(!am9_read(a,(unsigned long)&r));
     busy=false;
     segments=1;
   }
   am9_free(a);fh.am9=NULL;assert(!allocated);
   printf("%dx%d -> %dx%d views=%d swap=%d OK\n",w,h,vw,vh,views,swap);
 }
 free(dst);
}
