// SPDX-License-Identifier: GPL-2.0-only
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

extern "C" void* am9_create(const char*);
extern "C" void am9_destroy(void*);
extern "C" int am9_infer(void*,const float*,float*);

int main()
{
  using Clock=std::chrono::steady_clock;
  constexpr int w=128,h=64;
  std::vector<float> pixels(6*w*h),flow(8*w*h);
  void* ctx=am9_create("/usr/share/am9/rife");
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
    int err=am9_infer(ctx,pixels.data(),flow.data());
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
  std::printf("AM9 RIFE ADLA 128x64 one eye median=%.2fms p95=%.2fms dxA=%.2f dxB=%.2f expected ~-4/+4\n",
              times[16],times[30],left/count,right/count);
  return left/count<-1 && right/count>1 ? 0 : 7;
}
