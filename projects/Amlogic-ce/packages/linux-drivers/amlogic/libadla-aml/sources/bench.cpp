// SPDX-License-Identifier: GPL-2.0-only
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

extern "C" void* am9_create_v2(const char*,int);
extern "C" void am9_destroy(void*);
extern "C" int am9_infer_at(void*,const float*,float*,float);

int test(int w,float phase)
{
  using Clock=std::chrono::steady_clock;
  const int h=w/2;
  std::vector<float> pixels(6*w*h),flow(8*w*h);
  void* ctx=am9_create_v2("/usr/share/am9/rife",w);
  if(!ctx){std::puts("AM9 RIFE ADLA model load failed");return 1;}
  std::vector<double> times;
  double left=0,right=0;
  int count=0;
  for(int n=0;n<34;n++)
  {
    for(int t=0;t<2;t++)for(int y=0;y<h;y++)for(int x=0;x<w;x++)
    {
      int u=x+128-t*8-n%7;
      float v=.08f+.55f*((u/13+y/11)%2)+.003f*((u*3+y*7)%89);
      std::fill_n(&pixels[((t*h+y)*w+x)*3],3,v);
    }
    auto start=Clock::now();
    int err=am9_infer_at(ctx,pixels.data(),flow.data(),phase);
    if(err){std::printf("AM9 RIFE ADLA inference error=%d\n",err);am9_destroy(ctx);return err;}
    if(n<2)continue;
    times.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
    for(int y=12;y<h-12;y++)for(int x=24;x<w-24;x++)
    {
      auto* f=&flow[(y*w*2+x)*4];
      left+=f[0];right+=f[2];++count;
    }
  }
  am9_destroy(ctx);
  std::sort(times.begin(),times.end());
  std::printf("AM9 RIFE ADLA %dx%d phase=%.2f one eye median=%.2fms p95=%.2fms dxA=%.2f dxB=%.2f expected %.2f/%.2f\n",
              w,h,double(phase),times[16],times[30],left/count,right/count,-8.*phase,8.*(1.-phase));
  return std::abs(left/count+8.*phase)<1.5 && std::abs(right/count-8.*(1.-phase))<1.5 ? 0 : 7;
}

int main()
{
  int status=0;
  for(int w:{128,192})for(float phase:{.5f,.2f,.8f})
    status=std::max(status,test(w,phase));
  return std::max(status,test(256,.5f));
}
