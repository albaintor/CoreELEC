// SPDX-License-Identifier: GPL-2.0-or-later
#include <EGL/egl.h>
#include "AM9GLES.h"
#include "../DVDCodecs/Video/AM9Align.h"
#include <iostream>
#include <cstdio>
#include <cerrno>
#include <cassert>
static int pattern(int x,int y,int step,int speed,int mode)
{
 int shift=step*speed;
 if(mode==0 && x>=86+shift && x<198+shift && y>=23 && y<158)
   return ((x-shift+2*y)/7)%2 ? 214:166;
 if(mode==3)x+=y<90?shift:-shift;
 int u=x+512-(mode==1?shift:0);
 if(mode==2)y+=512-shift;
 return 35+(u*5+y*3)%48+((u/23+y/11)%2)*23;
}
int main(int argc,char** argv){
auto d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
assert(eglInitialize(d,nullptr,nullptr));
EGLConfig cfg;EGLint count;
EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_NONE};
assert(eglChooseConfig(d,attrs,&cfg,1,&count));
EGLint ca[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
auto c=eglCreateContext(d,cfg,EGL_NO_CONTEXT,ca);
assert(eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,c));
using namespace AM9;
assert(argc==2);
assert(GPU::NextLevel(4,59.94,59.94,5.,300,120)==2);
assert(GPU::NextLevel(3,59.94,59.94,5.,300,120)==2);
assert(GPU::NextLevel(2,59.94,59.94,5.,300,190)==1);
assert(GPU::NextLevel(1,59.94,59.94,5.,300,120)==1);
assert(GPU::NextLevel(3,59.94,23.976,5.,300,120)==3);
assert(GPU::NextLevel(3,59.94,59.94,5.,120,120)==3);
assert(GPU::NextLevel(3,59.94,59.94,5.,300,295)==3);
assert(GPU::NextLevel(3,50.,50.,5.,250,240)==3);
assert(GPU::NextLevel(4,59.94,59.94,5.087,227,46)==1);
assert(GPU::NextLevel(4,59.94,59.94,5.043,220,44)==1);
assert(GPU::NextLevel(4,59.94,59.94,2.1,92,19)==1);
assert(GPU::NextLevel(4,59.94,59.94,2.1,19,19)==4);
assert(GPU::NextLevel(4,59.94,23.976,5.087,227,46)==4);
// Reject a valid-sized allocation at EGL, without touching live textures.
{
 Import importer;
 importer.checked=true;
 importer.create=[](EGLDisplay,EGLContext,EGLenum,EGLClientBuffer,const EGLint*)->EGLImageKHR{
   return EGL_NO_IMAGE_KHR;
 };
 FILE* tmp=std::tmpfile();
 assert(tmp && !ftruncate(fileno(tmp),128*64*3/2));
 int offsets[]={0,8192,10240},pitches[]={128,64,64};
 Tex planes[3]{};
 for(int i=0;i<3;i++)planes[i].Init(i?64:128,i?32:64,GL_R8);
 GLuint original=planes[0].id;
 assert(!importer.Bind(0,fileno(tmp),offsets,pitches,planes));
 assert(importer.disabled && planes[0].id==original && importer.live[0]<0);
 // Mock only the EGL functions. Use real GLES textures and sync objects
 // to verify that eviction retains the duplicate until its fence signals.
 importer.disabled=false;
 importer.create=[](EGLDisplay,EGLContext,EGLenum,EGLClientBuffer,const EGLint*)->EGLImageKHR{
   return reinterpret_cast<EGLImageKHR>(uintptr_t(1));
 };
 importer.target=[](GLenum target,void*){glTexImage2D(target,0,GL_R8,16,16,0,GL_RED,GL_UNSIGNED_BYTE,nullptr);};
 importer.destroy=[](EGLDisplay,EGLImageKHR)->EGLBoolean{return EGL_TRUE;};
 assert(importer.Bind(0,fileno(tmp),offsets,pitches,planes));
 int retained=importer.live[0];
 assert(retained>=0 && retained!=fileno(tmp));
 importer.Retire(0);
 assert(fcntl(retained,F_GETFD)>=0);
 glFinish();
 importer.Collect(false);
 assert(fcntl(retained,F_GETFD)<0 && errno==EBADF);
 GLuint first=planes[0].id;
 for(int k=0;k<12;k++){
   assert(importer.Bind(0,fileno(tmp),offsets,pitches,planes,true));
   assert(planes[0].id==first && importer.reused==unsigned(k+1));
   importer.Retire(0);
 }
 importer.target=[](GLenum target,void*){
   static int calls=0;
   if(++calls==2)glBindTexture(GL_TEXTURE_2D+1,0);
   else glTexImage2D(target,0,GL_R8,16,16,0,GL_RED,GL_UNSIGNED_BYTE,nullptr);
 };
 assert(importer.Bind(0,fileno(tmp),offsets,pitches,planes,true));
 assert(importer.reuseFailed && !importer.disabled && planes[0].id!=first);
 importer.Clear();
 for(auto& plane:planes)plane.Clear();
 fclose(tmp);
}
GPU gpu;
std::vector<FlowHalf> packed;
auto pack=[&](const std::vector<float>& f){
  int w=gpu.adlaWidth;
  packed.resize(f.size()/2);
  for(size_t i=0;i<f.size();i+=4*w*w)PackFlow(f.data()+i,packed.data()+i/2,w);
  return packed.data();
};
// The codec aligns the packed vectors before the renderer receives them.
std::vector<FlowHalf> aligned;
auto refine=[&](const GPU::Frame* frames,int w,int h,const std::vector<float>& f,int eyes=2){
  const FlowHalf* raw=pack(f);
  const int aw=gpu.adlaWidth;
  const float ratio=AdlaAspect(w,h,eyes);
  gpu.gridW=Aligner::Cells(w/eyes);
  gpu.gridH=Aligner::Cells(h);
  const size_t cells=size_t(gpu.gridW)*gpu.gridH*4;
  aligned.resize(eyes*cells);
  Aligner aligner;
  for(int eye=0;eye<eyes;++eye){
    EyeLuma luma[2];
    for(int i=0;i<2;++i)
      luma[i].Build(frames[i].plane[0]+eye*w/eyes,frames[i].stride[0],w/eyes,h);
    aligner.Run(luma[0],luma[1],raw+eye*aw*aw*2,aw,std::min(1.f,ratio),std::min(1.f,1.f/ratio),
                w/eyes,h,aligned.data()+eye*cells);
  }
  return aligned.data();
};
gpu.level=3;
gpu.adaptive=false;
assert(!gpu.Reduce() && gpu.Depth()==3);
gpu.adaptive=true;
for(int n:{2,1,0})assert(gpu.Reduce() && gpu.Depth()==n);
assert(!gpu.Reduce());
gpu.refinement=-1;
gpu.level=4;
gpu.neuralMode=2;
assert(gpu.Reduce() && gpu.neuralMode==1);
assert(gpu.Reduce() && gpu.neuralMode==0);
assert(!gpu.Reduce());
gpu.neuralMode=1;
GLuint fbo;glGenFramebuffers(1,&fbo);
glBindFramebuffer(GL_FRAMEBUFFER,fbo);
const int maxLevel=std::strcmp(argv[1],"--no-model")==0?3:4;
for(int eyes:{1,2})for(int level=1;level<=maxLevel;level++){
 const int w=128*eyes,h=64;
 GPU::Frame frames[3];
 std::vector<uint8_t> data[3][3];
 for(int i=0;i<3;i++){
   frames[i].serial=i+1;
   for(int p=0;p<3;p++){
     int s=p?2:1,stride=w/s+8;
     auto& v=data[i][p];v.resize(stride*h/s);
     for(int y=0;y<h/s;y++)for(int x=0;x<w/s;x++)
       v[stride*y+x]=(x*s>=128?135:20)+(p?30*p:((x%128>=40+i*6 && x%128<80+i*6)?90:0));
     frames[i].stride[p]=stride;
     frames[i].plane[p]=v.data();
   }
 }
 // A rejected import must preserve the upload and CPU sync path.
 int access[2]{};
 if(level==1){
   frames[0].fd=open("/dev/null",O_RDONLY|O_CLOEXEC);
   assert(frames[0].fd>=0);
   frames[0].buffer=access;
   frames[0].sync=[](void* data,bool start){++static_cast<int*>(data)[start?0:1];};
 }
 for(int i=0;i<2;i++)for(float t:{0.f,.4f,.8f,.2f,.6f}){
   GLuint ids[3]{};
   // Kodi may leave a pending GL_INVALID_VALUE and non-default unpack state.
   glPixelStorei(GL_UNPACK_SKIP_PIXELS,2);
   glPixelStorei(GL_UNPACK_SKIP_ROWS,1);
   glPixelStorei(GL_UNPACK_ALIGNMENT,3);
   if(!gpu.Render(frames[i],frames[i+1],w,h,eyes,level,t,argv[1],ids)){
     std::cerr<<gpu.error<<std::endl;return 1;
   }
   assert(gpu.prior==GL_INVALID_VALUE);
   GLint saved;
   glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&saved);assert(saved==2);
   glGetIntegerv(GL_UNPACK_SKIP_ROWS,&saved);assert(saved==1);
   for(int p=0;p<3;p++){
     int s=p?2:1;
     glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,ids[p],0);
     std::vector<uint8_t> pix(w*h*4);
     glReadPixels(0,0,w/s,h/s,GL_RGBA,GL_UNSIGNED_BYTE,pix.data());
     assert(glGetError()==GL_NO_ERROR);
     for(int y=0;y<h/s;y++)for(int x=0;x<w/s;x++){
       int z=pix[(y*w/s+x)*4];
       assert(x*s>=128 ? z>=134 : z<=111);
       if(p)assert(z==(x*s>=128?135:20)+30*p);
     }
     if(!p && t==.8f)assert(pix[(32*w+41+i*6)*4]<109);
   }
 }
 if(level==1){
   assert(gpu.dma.disabled && gpu.dma.copied && !gpu.dma.imported);
   assert(access[0] && access[0]==access[1]);
   close(frames[0].fd);frames[0].fd=-1;
   GLuint ids[3]{};
   std::vector<float> fields(eyes*128*64*8);
   gpu.adlaData=pack(fields);
   assert(gpu.Render(frames[0],frames[1],w,h,eyes,1,.4f,argv[1],ids));
   assert(gpu.useExternal);
   // A retired capture is released by the next draw of the same pair. It
   // must not stay pinned until another source picture is uploaded.
   {
     const unsigned uploads=gpu.dma.fallback;
     const int retired=open("/dev/null",O_RDONLY|O_CLOEXEC);
     assert(retired>=0 && uploads);
     gpu.dma.pending[0]={glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0),retired};
     glFinish();
     assert(gpu.Render(frames[0],frames[1],w,h,eyes,1,.4f,argv[1],ids));
     assert(fcntl(retired,F_GETFD)<0 && errno==EBADF);
     assert(gpu.dma.fallback==uploads);
   }
   gpu.adlaData=nullptr;
   assert(gpu.Render(frames[0],frames[1],w,h,eyes,1,.8f,argv[1],ids));
   assert(gpu.useExternal);
   assert(gpu.Render(frames[1],frames[2],w,h,eyes,1,.2f,argv[1],ids));
   assert(!gpu.useExternal);
   // Late HD midpoint must replace Fast, then stay cached for the next phase.
   gpu.adlaWidth=256;
   fields.assign(eyes*256*256*4,0.f);
   gpu.adlaData=pack(fields);
   assert(gpu.Render(frames[1],frames[2],w,h,eyes,1,.4f,argv[1],ids));
   assert(gpu.useExternal && gpu.guide.id);
   gpu.adlaData=nullptr;
   assert(gpu.Render(frames[1],frames[2],w,h,eyes,1,.8f,argv[1],ids));
   assert(gpu.useExternal);
   for(int eye=0;eye<eyes;eye++)assert(gpu.trajectory[eye].w==w/eyes/4);
   gpu.lean=true;
   for(bool direct:{false,true}){
     gpu.projectionOnly=direct;
     gpu.adlaData=pack(fields);
     assert(gpu.Render(frames[0],frames[1],w,h,eyes,1,.4f,argv[1],ids));
     assert(gpu.useExternal && gpu.trajectory[0].w==256);
     assert(gpu.Render(frames[1],frames[2],w,h,eyes,1,.6f,argv[1],ids));
     assert(gpu.times.samples[2].n);
   }
   gpu.temporal=true;
   auto motion=[&](float dx){
     for(int eye=0;eye<eyes;eye++)for(int y=0;y<128;y++)for(int x=0;x<256;x++){
       auto v=&fields[((eye*128+y)*512+x)*4];
       v[2]=(eye?-dx:dx)*2.f;
       v[256*4]=.5f;
     }
     gpu.adlaData=pack(fields);
   };
   motion(8.f);
   assert(gpu.Render(frames[0],frames[1],w,h,eyes,1,.4f,argv[1],ids));
   assert(!gpu.historyPairs);
   motion(8.5f);
   assert(gpu.Render(frames[1],frames[2],w,h,eyes,1,.6f,argv[1],ids));
   assert(gpu.historyPairs==1);
   for(int eye=0;eye<eyes;eye++){
     assert(gpu.historyEnd[eye]==frames[2].serial);
     assert(gpu.coarse[eye].id!=gpu.trajectory[eye].id);
     glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,gpu.trajectory[eye].id,0);
     float sample[4]{};
     glReadPixels(48,64,1,1,GL_RGBA,GL_FLOAT,sample);
     assert(glGetError()==GL_NO_ERROR);
     assert(std::abs(sample[0]-(eye?-8.375f:8.375f))<.02f);
   }
   assert(gpu.Render(frames[0],frames[1],w,h,eyes,1,.4f,argv[1],ids));
   assert(gpu.historyPairs==1);
   gpu.temporal=false;
   gpu.lean=gpu.projectionOnly=false;
   // Distinct masks on the same pair must update both eyes at each phase.
   for(int aw:{128,192}){
     gpu.adlaWidth=aw;
     gpu.adlaExact=true;
     fields.assign(eyes*aw*aw*4,0.f);
     for(int k=0;k<2;k++){
       for(int eye=0;eye<eyes;eye++)for(int y=0;y<aw/2;y++)
         for(int x=aw;x<aw*2;x++)
           fields[((eye*aw/2+y)*2*aw+x)*4]=float(k^eye);
       gpu.adlaData=pack(fields);
       assert(gpu.Render(frames[0],frames[1],w,h,eyes,1,k?.8f:.2f,argv[1],ids));
       assert(gpu.externalExact);
       glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,ids[0],0);
       for(int eye=0;eye<eyes;eye++){
         uint8_t rgba[4]{};
         glReadPixels(eye*128+42,30,1,1,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
         assert(glGetError()==GL_NO_ERROR);
         assert(rgba[0]==(eye?135:20)+90*(k^eye));
       }
     }
     gpu.adlaData=nullptr;
     assert(gpu.Render(frames[0],frames[1],w,h,eyes,1,.6f,argv[1],ids));
     assert(!gpu.useExternal);
   }
   gpu.adlaWidth=128;
   gpu.adlaExact=false;
 }
 if(level==2 || level==3){
   GLuint ids[3]{};
   auto program=gpu.search.id;
   assert(gpu.Render(frames[1],frames[2],w,h,eyes,1,.4f,argv[1],ids));
   assert(gpu.search.id==program && gpu.flow.w==2*eyes && gpu.Depth()==0);
 }
 if(level==4 && eyes==1){
   auto luma=[&](float t){
     GLuint ids[3]{};
     assert(gpu.Render(frames[0],frames[1],w,h,eyes,4,t,argv[1],ids));
     glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,ids[0],0);
     std::vector<uint8_t> pixels(w*h*4);
     glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
     assert(glGetError()==GL_NO_ERROR);
     return pixels;
   };
   const auto first=luma(.2f);
   const auto later=luma(.8f);
   assert(first!=later);
   const bool computed=gpu.net.compute.id!=0;
   gpu.Clear();
   gpu.net.allowCompute=false;
   const auto reference=luma(.2f);
   double error=0;
   for(size_t i=0;i<first.size();i+=4)error+=std::abs(int(first[i])-reference[i]);
   std::cout<<"RIFE compute="<<computed<<" fragment MAE="<<error/(w*h)<<std::endl;
   assert(error/(w*h)<1.);
   gpu.neuralMode=0;
   luma(.4f);
   assert(!gpu.precise);
   gpu.neuralMode=2;
   luma(.4f);
   assert(gpu.net.W==256 && gpu.net.H==160 && gpu.precise);
   gpu.neuralMode=1;
   gpu.net.allowCompute=true;
 }
 gpu.Clear();
 std::cout<<eyes<<" view(s) profile "<<level<<" OK"<<std::endl;
}
// Stereo midpoint flow. A background patch is visible only in B for
// the left eye, only in A for the right eye. Exercise both transport modes.
{
 constexpr int aw=192,w=768,h=192;
 GPU::Frame frames[2];
 std::vector<uint8_t> data[2][3];
 for(int i=0;i<2;++i){
   frames[i].serial=1701+i;
   for(int p=0;p<3;++p){
     const int s=p?2:1;
     data[i][p].assign(w*h/s/s,i?200:40);
     frames[i].plane[p]=data[i][p].data();
     frames[i].stride[p]=w/s;
   }
 }
 gpu.lean=gpu.projectionOnly=true;
 gpu.adlaWidth=aw;
 std::vector<float> f(2*aw*aw*4);
 for(int eye=0;eye<2;++eye)for(int y=0;y<aw/2;++y)for(int x=0;x<aw;++x){
   auto v=&f[4*(eye*aw*aw+2*aw*y+x)];
   v[aw*4]=eye?.70f:.30f;
 }
 gpu.adlaData=pack(f);
 for(float t:{.2f,.4f,.5f,.6f,.8f}){
   GLuint ids[3]{};
   assert(gpu.Render(frames[0],frames[1],w,h,2,1,t,argv[1],ids));
   for(int p=0;p<3;++p){
     glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,ids[p],0);
     for(int eye=0;eye<2;++eye){
       uint8_t pixel[4]{};
       glReadPixels((1+2*eye)*w/(p?8:4),24,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
       assert(glGetError()==GL_NO_ERROR);
       const int err=std::abs(int(pixel[0])-(eye?40:200));
       if(!p)std::cout<<"stereo phase="<<t<<" eye="<<eye<<" error="<<err<<std::endl;
       assert(err<12);
     }
   }
 }
 gpu.adlaData=nullptr;gpu.lean=gpu.projectionOnly=false;gpu.Clear();
}
// A moving rectangle in each eye. One flow column mixes foreground
// and background at the leading edge. The two eyes move oppositely.
{
 constexpr int aw=192,w=768,h=192;
 GPU::Frame frames[2];
 std::vector<uint8_t> data[2][3];
 for(int i=0;i<2;++i){
   frames[i].serial=1801+i;
   for(int p=0;p<3;++p){
     const int s=p?2:1;
     data[i][p].assign(w*h/s/s,32);
     frames[i].plane[p]=data[i][p].data();
     frames[i].stride[p]=w/s;
     for(int eye=0;eye<2;++eye){
       const int left=eye*w/2+112+48*(eye?1-i:i);
       for(int y=32/s;y<160/s;++y)
         std::fill_n(&data[i][p][y*w/s+left/s],112/s,208);
     }
   }
 }
 gpu.lean=gpu.projectionOnly=true;
 gpu.adlaWidth=aw;
 std::vector<float> f(2*aw*aw*4);
 for(int eye=0;eye<2;++eye)for(int y=0;y<aw/2;++y)for(int x=0;x<aw;++x){
   auto v=&f[4*(eye*aw*aw+2*aw*y+x)];
   if(x>=68 && x<124 && y>=16 && y<80)v[2]=(eye?-1:1)*(x==70?12.f:24.f);
   v[aw*4]=.5f;
 }
 for(int enabled:{0,1}){
   if(enabled)gpu.adlaData=refine(frames,w,h,f);
   else gpu.adlaData=pack(f);
   frames[0].serial+=2;
   frames[1].serial+=2;
   GLuint ids[3]{};
   assert(gpu.Render(frames[0],frames[1],w,h,2,1,.5f,argv[1],ids));
   for(int p=0;p<3;++p){
     glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,ids[p],0);
     for(int eye=0;eye<2;++eye){
       uint8_t pixel[4]{};
       glReadPixels((eye*w/2+141)/(p?2:1),48,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
       assert(glGetError()==GL_NO_ERROR);
       const int err=std::abs(int(pixel[0])-208);
       std::cout<<"aligned="<<enabled<<" plane="<<p<<" eye="<<eye<<" error="<<err<<std::endl;
       assert(enabled?err<4:err>40);
     }
   }
 }
 gpu.adlaData=nullptr;gpu.gridW=gpu.gridH=0;gpu.lean=gpu.projectionOnly=false;gpu.Clear();
}
// The network reports no motion for a slow pan, below one of its pixels.
// Recover it on the source pictures, for each eye separately, at every phase.
// Two unrelated pictures must keep the vectors of the network.
for(int eyes:{1,2})for(bool match:{true,false})
{
 const int aw=eyes==1?256:192,w=1280*eyes,h=720;
 const int pan[2]={7,-4};
 GPU::Frame frames[2];
 std::vector<uint8_t> data[2][3];
 auto texel=[](float x,float y){
   return 128.f+50.f*std::sin(x*.071f+std::cos(y*.043f))+30.f*std::sin(y*.093f-x*.031f);
 };
 auto picture=[&](int x,int y,int eye,float t){return texel(x-pan[eye]*t+eye*400,y);};
 for(int i=0;i<2;++i){
   frames[i].serial=2001+4*eyes+2*match+i;
   for(int p=0;p<3;++p){
     const int s=p?2:1;
     data[i][p].assign(w*h/s/s,128);
     frames[i].plane[p]=data[i][p].data();
     frames[i].stride[p]=w/s;
   }
   for(int y=0;y<h;++y)for(int x=0;x<w;++x)
     data[i][0][y*w+x]=std::lround(match || !i?picture(x%1280,y,x/1280,i):texel(y*3+900,x%1280*5));
 }
 gpu.lean=gpu.projectionOnly=true;
 gpu.adlaWidth=aw;
 std::vector<float> f(eyes*aw*aw*4);
 for(int eye=0;eye<eyes;++eye)for(int y=0;y<aw/2;++y)for(int x=0;x<aw;++x)
   f[4*(eye*aw*aw+2*aw*y+aw+x)]=.9f;
 for(float t:{.2f,.4f,.6f,.8f}){
   gpu.adlaData=t==.2f?refine(frames,w,h,f,eyes):nullptr;
   GLuint ids[3]{};
   assert(gpu.Render(frames[0],frames[1],w,h,eyes,1,t,argv[1],ids));
   assert(gpu.fieldAligned);
   for(int eye=0;eye<eyes;++eye){
     float vector[4]{};
     glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,gpu.vectors[eye].id,0);
     glReadPixels(gpu.vectors[eye].w/2,gpu.vectors[eye].h/2,1,1,GL_RGBA,GL_FLOAT,vector);
     if(!match){
       assert(std::hypot(vector[0],vector[1])<3.f);
       continue;
     }
     assert(std::hypot(vector[0]-pan[eye],vector[1])<.3f);
     glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,ids[0],0);
     std::vector<uint8_t> row(w*4);
     glReadPixels(0,h/2,w,1,GL_RGBA,GL_UNSIGNED_BYTE,row.data());
     assert(glGetError()==GL_NO_ERROR);
     double error=0;
     for(int x=32;x<1280-32;++x)error+=std::abs(row[4*(eye*1280+x)]-picture(x,h/2,eye,t));
     error/=1280-64;
     std::cout<<"slow pan views="<<eyes<<" phase="<<t<<" eye="<<eye<<" vector="<<vector[0]<<" MAE="<<error<<std::endl;
     assert(error<1.);
   }
 }
 gpu.adlaData=nullptr;gpu.gridW=gpu.gridH=0;gpu.lean=gpu.projectionOnly=false;gpu.Clear();
}
// A mixed vector on a large displacement should recover its neighbour.
// At the left border only B has a valid sample, despite A's strong mask.
{
 constexpr int w=256,h=128;
 GPU::Frame frames[2];
 std::vector<uint8_t> data[2][3];
 for(int i=0;i<2;i++){
   frames[i].serial=901+i;
   for(int p=0;p<3;p++){
     int scale=p?2:1;
     data[i][p].assign(w*h/scale/scale,i?180:40);
     frames[i].plane[p]=data[i][p].data();
     frames[i].stride[p]=w/scale;
   }
   for(int y=0;y<h;y++)for(int x=32;x<w;x++)
     data[i][0][y*w+x]=x>=128+16*i?220:40;
 }
 gpu.temporal=gpu.lean=gpu.projectionOnly=true;
 gpu.adlaWidth=w;
 std::vector<float> raw(w*w*4);
 for(int y=0;y<h;y++)for(int x=0;x<w;x++){
   auto v=&raw[4*(2*y*w+x)];
   v[2]=x==134?8.f:16.f;
   v[w*4]=x<32?.95f:.5f;
 }
 gpu.adlaData=pack(raw);
 GLuint ids[3]{};
 assert(gpu.Render(frames[0],frames[1],w,h,1,1,.5f,argv[1],ids));
 glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,gpu.trajectory[0].id,0);
 float flow[4]{};
 glReadPixels(134,64,1,1,GL_RGBA,GL_FLOAT,flow);
 assert(std::abs(flow[0]-16.f)<.01f);
 for(int p=0;p<3;p++){
   glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,ids[p],0);
   uint8_t sample[4]{};
   glReadPixels(1,32,1,1,GL_RGBA,GL_UNSIGNED_BYTE,sample);
   assert(glGetError()==GL_NO_ERROR && sample[0]==180);
 }
 gpu.temporal=gpu.lean=gpu.projectionOnly=false;
 gpu.adlaData=nullptr;gpu.Clear();
}
// A moving foreground crosses a static background. Model the soft visibility
// at a disocclusion with a partially confident mask, in both directions.
for(int direction:{-1,1}){
 const int w=256,h=128,aw=128;
 GPU::Frame frames[2];
 std::vector<uint8_t> data[2][3];
 for(int i=0;i<2;++i){
   frames[i].serial=601+i;
   for(int p=0;p<3;++p){
     int s=p?2:1;
     data[i][p].assign(w*h/s/s,p?128:40);
     frames[i].plane[p]=data[i][p].data();frames[i].stride[p]=w/s;
     int start=(64+64*(direction>0?i:1-i))/s;
     for(int y=0;y<h/s;y++)
       std::fill_n(&data[i][p][w/s*y+start],64/s,p?192:200);
   }
 }
 gpu.adlaWidth=aw;gpu.adlaExact=true;
 std::vector<float> f(aw*aw*4,0.f);
 for(float t:{.2f,.4f,.6f,.8f}){
   float left=64+64*(direction>0?t:1-t);
   for(int y=0;y<aw/2;y++)for(int x=0;x<aw;x++){
     float u=2*x+1;
     float* v=&f[(2*aw*y+x)*4];
     bool fg=u>=left && u<left+64;
     v[0]=fg?-32*direction*t:0;v[2]=fg?32*direction*(1-t):0;
     v[aw*4]=fg?.5f:((u<128)==(direction>0)?.30f:.70f);
   }
   gpu.adlaData=pack(f);
   GLuint ids[3]{};
   assert(gpu.Render(frames[0],frames[1],w,h,1,1,t,argv[1],ids));
   for(int p=0;p<3;p++){
     int s=p?2:1;
     glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,ids[p],0);
     std::vector<uint8_t> pix(w/s*4);
     glReadPixels(0,32/s,w/s,1,GL_RGBA,GL_UNSIGNED_BYTE,pix.data());
     assert(glGetError()==GL_NO_ERROR);
     int err=0,n=0;
     for(int x=64/s;x<192/s;x++){
       float u=(x+.5f)*s;
       if(u>=left && u<left+64)continue;
       err+=std::abs(int(pix[4*x])-(p?128:40));++n;
     }
     std::cout<<"occlusion "<<direction<<" phase="<<t<<" plane="<<p<<" MAE="<<double(err)/n<<std::endl;
     assert(n>0 && double(err)/n<(p?5.0:10.0));
   }
 }
 gpu.adlaData=nullptr;gpu.adlaExact=false;gpu.Clear();
}
// Replay the measured per-phase mean vectors on a known translation.
// The source texture and constant fields are synthetic, not captured video.
for(int mode:{0,1,2})for(bool still:{false,true}){
 const int aw=mode==0?128:192;gpu.lean=mode==2;
 const int w=1920,h=1080;
 const int shift=still?0:(aw==128?135:90);
 GPU::Frame frames[2];
 std::vector<uint8_t> data[2][3];
 auto pixel=[](int x,int y){
   x+=1024;
   return 36+((x/27+y/23)%2)*114+(x*3+y*5)%58;
 };
 for(int i=0;i<2;++i){
   frames[i].serial=501+i;
   for(int p=0;p<3;++p){
     int s=p?2:1;
     data[i][p].assign(w*h/s/s,128);
     frames[i].plane[p]=data[i][p].data();frames[i].stride[p]=w/s;
   }
   for(int y=0;y<h;y++)for(int x=0;x<w;x++)data[i][0][w*y+x]=pixel(x-i*shift,y);
 }
 gpu.adlaWidth=aw;
 gpu.adlaExact=true;
 std::vector<float> f(aw*aw*4,.5f);
 for(float t:{.2f,.5f,.8f}){
   float a=t<.5f?-2.09f:t>.5f?-5.98f:-4.24f;
   float b=t<.5f?6.13f:t>.5f?2.05f:3.68f;
   if(aw==192){
     a=t<.5f?-2.06f:t>.5f?-6.09f:-4.48f;
     b=t<.5f?6.15f:t>.5f?1.84f:3.78f;
   }
   if(still){a+=8*t;b-=8*(1-t);}
   for(int y=0;y<aw/2;y++)for(int x=0;x<aw;x++){
     float* v=&f[(2*aw*y+x)*4];
     v[0]=a;v[1]=0;v[2]=b;v[3]=0;
   }
   gpu.adlaData=pack(f);
   GLuint ids[3]{};
   assert(gpu.Render(frames[0],frames[1],w,h,1,1,t,argv[1],ids));
   assert(gpu.externalExact);
   glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,ids[0],0);
   std::vector<uint8_t> pix(w*h*4);
   glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pix.data());
   assert(glGetError()==GL_NO_ERROR);
   double error=0;
   int n=0;
   float d=t*shift;
   int k=int(d);
   for(int y=32;y<h-32;y+=2)for(int x=180;x<w-180;x+=2){
     float expected=pixel(x-k,y)*(1-(d-k))+pixel(x-k-1,y)*(d-k);
     error+=double(std::abs(pix[(y*w+x)*4]-expected));n++;
   }
   std::cout<<"exact replay "<<aw<<" shift="<<shift<<" t="<<t<<" MAE="<<error/n<<std::endl;
   assert(error/n < (still ? 0.5 : 4.0));
 }
 gpu.adlaData=nullptr;gpu.adlaExact=false;gpu.adlaWidth=128;
 gpu.Clear();
}
gpu.lean=false;
// Feed known midpoint vectors with a common bias and a scale error. The
// lower half moves vertically in the opposite direction to the upper half.
for(int aw:{128,256})for(int h:{360,1080})for(int speed:{0,1,2}){
 const int w=h*16/9;
 GPU::Frame frames[2];
 std::vector<uint8_t> data[2][3];
 auto pixel=[&](int x,int y,int k){
   int v=y+(y<h/2?-1:1)*k*speed+256;
   return 32+((v/9+x/13)%2)*130+(v*3+x*5)%48;
 };
 for(int i=0;i<2;++i){
   frames[i].serial=101+i;
   for(int p=0;p<3;++p){
     int s=p?2:1;
     data[i][p].assign(w*h/s/s,128);
     frames[i].plane[p]=data[i][p].data();frames[i].stride[p]=w/s;
   }
   for(int y=0;y<h;y++)for(int x=0;x<w;x++)data[i][0][w*y+x]=pixel(x,y,5*i);
 }
 std::vector<float> f(aw*aw*4,.5f);
 for(int y=0;y<aw/2;y++)for(int x=0;x<aw;x++){
   float* v=&f[(2*aw*y+x)*4];
   v[0]=-.22f;v[2]=.04f;
   float dy=(y<aw/4?1.f:-1.f)*speed*2.5f*(aw/2)/h;
   v[1]=-dy-.13f;v[3]=dy+.07f;
 }
 gpu.adlaWidth=aw;gpu.adlaData=pack(f);
 int n=0,error=0;
 for(float t:{.4f,.8f,.2f,.6f}){
   GLuint ids[3]{};
   assert(gpu.Render(frames[0],frames[1],w,h,1,1,t,argv[1],ids));
   assert(gpu.useExternal);
   glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,ids[0],0);
   std::vector<uint8_t> pix(w*h*4);
   glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pix.data());
   assert(glGetError()==GL_NO_ERROR);
   for(int y=24;y<h-24;y++)for(int x=24;x<w-24;x++){
     if(abs(y-h/2)<24)continue;
     error+=abs(int(pix[(y*w+x)*4])-pixel(x,y,int(t*5+.5f)));n++;
   }
 }

 std::cout<<"ADLA synthetic width="<<aw<<" h="<<h<<" dy="<<5*speed<<" MAE "<<double(error)/n<<std::endl;
 assert(double(error)/n<(speed?5.:.1));
 gpu.adlaWidth=128;gpu.adlaData=nullptr;
 gpu.Clear();
}
for(int profile:{1,2,3})for(int sp:{1,2,3,4,5,6})for(int mode:{0,1,2,3}){
 const int w=320,h=180;
 GPU::Frame frames[2];
 std::vector<uint8_t> data[2][3];
 for(int i=0;i<2;++i){
   frames[i].serial=11+i;
   for(int p=0;p<3;++p){
     int s=p?2:1;
     data[i][p].assign(w*h/s/s,128);
     frames[i].plane[p]=data[i][p].data();frames[i].stride[p]=w/s;
   }
   for(int y=0;y<h;++y)for(int x=0;x<w;++x)data[i][0][w*y+x]=pattern(x,y,5*i,sp,mode);
 }
 int error=0,ghost=0,n=0;
 for(int k=1;k<5;++k){
   GLuint ids[3]{};
   assert(gpu.Render(frames[0],frames[1],w,h,1,profile,k*.2f,argv[1],ids));
   GLuint repeat[3]{};
   assert(gpu.Render(frames[0],frames[1],w,h,1,profile,k*.2f,argv[1],repeat));
   for(int plane=0;plane<3;plane++)assert(ids[plane]==repeat[plane]);
   glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,ids[0],0);
   std::vector<uint8_t> pix(w*h*4);
   glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pix.data());
   assert(glGetError()==GL_NO_ERROR);
   for(int y=8;y<h-8;y++)for(int x=24;x<w-24;x++){
     int diff=abs(int(pix[(y*w+x)*4])-pattern(x,y,k,sp,mode));
     error+=diff;ghost+=diff>60;n++;
   }
 }
 assert(double(error)/n < (mode==2?6.0:16.0));
 assert(ghost<(profile==1?3300:1300));
 std::cout<<profile<<" step="<<sp*5<<" mode="<<mode<<" MAE "<<double(error)/n<<" large errors "<<ghost<<std::endl;
 gpu.Clear();
}
// Adapt only the synthesized stereo raster. Both eye boundaries and
// the independent chroma planes must remain correct after resizing.
{
 const int w=256,h=128;
 GPU::Frame frames[2];
 std::vector<uint8_t> data[2][3];
 for(int i=0;i<2;++i){
   frames[i].serial=800+i;
   for(int p=0;p<3;++p){
     const int sc=p?2:1, pw=w/sc,ph=h/sc;
     data[i][p].resize(pw*ph);
     for(int y=0;y<ph;++y)for(int x=0;x<pw;++x)
       data[i][p][y*pw+x]=uint8_t(36+30*p+100*(x>=pw/2));
     frames[i].plane[p]=data[i][p].data(); frames[i].stride[p]=pw;
   }
 }
 gpu.adlaData=nullptr;gpu.adaptive=true;
 for(int k=0;k<3;++k){
   GLuint ids[3]{};
   assert(gpu.Render(frames[0],frames[1],w,h,2,1,.4f,argv[1],ids));
   for(int p=0;p<3;++p){
     const int sc=p?2:1, pw=(w*(4-k)/4)/sc,ph=(h*(4-k)/4)/sc;
     const auto& target=gpu.targets[gpu.writeIndex][p];
     assert(target.w==pw && target.h==ph);
     glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,ids[p],0);
     for(int e=0;e<2;++e){
       uint8_t sample[4]{};
       glReadPixels((2*e+1)*pw/4,ph/2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,sample);
       assert(glGetError()==GL_NO_ERROR);
       assert(abs(int(sample[0])-(36+30*p+100*e))<=1);
     }
   }
   assert(gpu.ReduceStereoWarp()==(k<2));
 }
 GLuint native[3]{};
 assert(gpu.Render(frames[0],frames[1],w,h,2,1,0.f,argv[1],native));
 assert(gpu.src[0][0].w==w);
 std::cout<<"stereo adaptive warp geometry and chroma OK"<<std::endl;
 gpu.Clear();
}

}
