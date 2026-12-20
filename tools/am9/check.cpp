// SPDX-License-Identifier: GPL-2.0-or-later
#include "AM9MVC.h"
#include "AM9Motion.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
using Bytes=std::vector<uint8_t>;
void pack(Bytes& out,const Bytes& data,int len)
{
  while (len--) out.push_back(data.size()>>(8*len));
  out.insert(out.end(),data.begin(),data.end());
}
int main(int argc,char** argv)
{
  assert(argc==2);
  for (auto fps:{24000.0/1001,24.0,25.0,30000.0/1001,30.0})
  {
    double next=0;
    int frames=0;
    for (int i=0;i<2400;++i)
    {
      double end=std::round((i+1)*1000.0/fps)*1000;
      while (AM9::Due(next,end))
      {
        next+=1000000.0/AM9::Target(fps);
        ++frames;
      }
    }
    assert(frames==std::lround(2400*AM9::Target(fps)/fps));
    std::cout<<fps<<" to "<<AM9::Target(fps)<<" : "<<frames<<" frames\n";
  }
  std::ifstream input(argv[1],std::ios::binary);
  Bytes raw{std::istreambuf_iterator<char>(input),{}};
  const Bytes start={0,0,1};
  std::vector<Bytes> nal;
  auto it=std::search(raw.begin(),raw.end(),start.begin(),start.end());
  while (it!=raw.end())
  {
    auto from=it+3;
    it=std::search(from,raw.end(),start.begin(),start.end());
    if (it>from && (*from&31)) nal.emplace_back(from,it);
  }
  assert(nal.size()>8 && (nal[1][0]&31)==15);
  Bytes cfg{1,100,0,40,255,225};
  pack(cfg,nal[0],2); cfg.push_back(1); pack(cfg,nal[2],2);
  Bytes ext{1,118,0,40,255,225};
  pack(ext,nal[1],2); ext.push_back(1); pack(ext,nal[3],2);
  cfg.insert(cfg.end(),{253,248,248,0,0,0,0,uint8_t(ext.size()+4),'m','v','c','C'});
  cfg.insert(cfg.end(),ext.begin(),ext.end());
  AM9::MVC mvc;
  assert(mvc.Open(cfg.data(),cfg.size()));
  for (int pass=0;pass<2;++pass)
  {
    int decoded=0,distinct=0;
    auto read=[&] {
      while (!mvc.ready.empty())
      {
        const auto& f=mvc.ready.front();
        assert(f.views[0].planes[0] && f.views[1].planes[0]);
        for (int y=0;y<f.height_Y;++y)
          if (std::memcmp(f.views[0].planes[0]+y*f.stride_Y,f.views[1].planes[0]+y*f.stride_Y,f.width_Y))
          {
            ++distinct;
            break;
          }
        ++decoded;
        mvc.Pop();
      }
    };
    Bytes packet;
    int count=0;
    for (size_t i=4;i<nal.size() && count<32;++i)
    {
      pack(packet,nal[i],4);
      if ((nal[i][0]&31)==20)
      {
        assert(mvc.Feed(packet.data(),packet.size(),count++*41708LL));
        packet.clear();
        read();
      }
    }
    assert(mvc.End());
    read();
    std::cout<<"pairs "<<decoded<<" distinct "<<distinct<<std::endl;
    assert(decoded==32 && distinct>0);
    mvc.Reset();
  }
}
