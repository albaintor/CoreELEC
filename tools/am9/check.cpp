// SPDX-License-Identifier: GPL-2.0-or-later
#include "AM9MVC.h"
#include "../../VideoRenderers/AM9Hdmi.h"
#include "AM9Motion.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using Bytes=std::vector<uint8_t>;
void pack(Bytes& out,const Bytes& data,int len)
{
  while (len--) out.push_back(data.size()>>(8*len));
  out.insert(out.end(),data.begin(),data.end());
}
int main(int argc,char** argv)
{
  assert(argc==2);
  // Constant pans in both directions. The second pair spans a skipped
  // source picture. Verify the match against independently translated RGB.
  {
    constexpr int w=192,h=96;
    std::vector<float> raw(w*h*8),rgb(w*h*6);
    for(int dx:{-6,-3,3,6})
    {
      for(int y=0;y<h;++y)for(int x=0;x<w;++x)
      {
        const int i=y*w+x;
        raw[4*(2*w*y+x)+2]=dx+.18f;
        for(int frame:{0,1})
        {
          const float u=float(x-dx*frame);
          rgb[3*(frame*w*h+i)+1]=.5f+.2f*std::sin(.37f*u+.19f*y)+.18f*std::cos(.29f*u-.4f*y);
        }
      }
      const auto pan=AM9::Pan192(raw.data(),rgb.data());
      std::cout<<"pan dx="<<dx<<" measured="<<pan[0]<<","<<pan[1]<<" strength="<<pan[2]<<std::endl;
      assert(pan[2]>.9f && std::abs(pan[0]-dx)<.04f && std::abs(pan[1])<.04f);
    }
    for(int y=0;y<h;++y)for(int x=0;x<w/2;++x)raw[4*(2*w*y+x)+2]=-6;
    assert(AM9::Pan192(raw.data(),rgb.data())[2]==0.f);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x)raw[4*(2*w*y+x)+2]=6;
    std::fill(rgb.begin(),rgb.end(),.5f);
    assert(AM9::Pan192(raw.data(),rgb.data())[2]==0.f);
  }
  assert(!AM9::WantsDouble(0,true) && AM9::WantsDouble(1,false));
  assert(AM9::WantsDouble(2,true) && !AM9::WantsDouble(2,false));
  assert(!AM9::FilmRate(25.) && !AM9::FilmRate(29.97));
  assert(AM9::FilmPhase(.4f,0)==.4f);
  assert(AM9::FilmPhase(.2f,4)==.25f && AM9::FilmPhase(.8f,4)==.75f);
  for(double rate:{24000.0/1001,24.0})
  {
    assert(AM9::FilmRate(rate));
    const double interval=1e6/rate;
    unsigned repeats=0,warps=0;
    int previous=-1;
    for(int tick=0;tick<6000;++tick)
    {
      const int pair=tick*2/5;
      const double a=std::round(pair*interval/1000.)*1000.;
      const double b=std::round((pair+1)*interval/1000.)*1000.;
      const float phase=AM9::FilmPhase(AM9::MVCPhase(tick*1e6/AM9::Target(rate),a,b-a),2);
      const int sample=pair*2+int(2*phase);
      assert(sample==(4*tick+2)/5);
      if(sample==previous){assert(phase==0.f);++repeats;}
      if(phase==.5f)++warps;
      previous=sample;
    }
    assert(warps==2400 && repeats==1200);
    std::cout<<"2x-repeat "<<rate<<" 6000 ticks, "<<warps<<" warps, "<<repeats<<" repeats\n";
  }
  {
    using HDMI=AM9::Hdmi3D;
    using Mode=HDMI::Mode;
    HDMI signal;
    std::vector<std::string> writes;
    auto send=[&](const char* command){writes.emplace_back(command);return true;};
    signal.Update(Mode::Off,true,send);
    signal.Update(Mode::SBS,false,send);
    for (int i=0;i<240;++i) signal.Update(Mode::SBS,false,send);
    signal.Update(Mode::SBS,true,send);
    signal.Update(Mode::TAB,false,send);
    signal.Update(Mode::Off,false,send);
    signal.Update(Mode::Off,true,send);
    assert((writes==std::vector<std::string>{"3dlr","3dlr","3dtb","3doff"}));
    int calls=0;
    auto fail=[&](const char*){++calls;return false;};
    auto t=HDMI::Clock::now();
    for (int i=0;i<100;++i)
      signal.Update(Mode::TAB,false,fail,t+std::chrono::milliseconds(i*20));
    assert(calls==3);
    signal.Update(Mode::TAB,true,send);
    signal.Update(Mode::Off,true,send);
    assert(writes.size()==6 && writes.back()=="3doff");
  }
  for(bool nativeFirst:{true,false})
  {
    AM9::PackedSignal signal;
    int writes=0;
    auto write=[&]{++writes;return true;};
    assert(!signal.Leaving());
    assert(signal.Write("3dlr",true,write));
    assert(signal.Leaving());
    assert(!signal.Write("3doff",true,[]{return false;}));
    assert(signal.Write("3doff",nativeFirst,write));
    assert(signal.Write("3doff",!nativeFirst,write));
    assert(writes==2);
    assert(signal.Write("3dtb",true,write));
    assert(signal.Write("3doff",true,write));
    assert(writes==4);
    assert(signal.Write("3dfp",false,write));
    assert(!signal.Leaving());
    assert(signal.Write("3doff",false,write));
    assert(writes==6);
  }
  {
    struct Frame {
      int id{};
      void CopyRef(const Frame& in){id=in.id;}
      void Reset(){id=0;}
    };
    AM9::StereoLead<Frame> q;
    Frame out;
    for(int n:{1,5,6,3000})
    {
      q.Clear();
      int expected=1;
      for(int i=1;i<=n;++i)
      {
        if(!q.Started())
        {
          if(q.Prime(Frame{i},out))
          {
            assert(i==6 && out.id==expected++ && q.Size()==5);
            while(q.Pop(out))assert(out.id==expected++);
          }
        }
        else assert(i==expected++);
      }
      while(q.Pop(out))assert(out.id==expected++);
      assert(expected==n+1);
    }
    q.Clear();
    assert(!q.Prime(Frame{42},out));
    q.Clear();
    assert(!q.Pop(out) && !q.Started());
    const double period=1001000.0/60;
    const double fps=60000.0/1001;
    // 24 -> 60 clock lattice, including rounded PTS and repeated eye draws.
    AM9::MVCClock clock;
    const double origin=2539303683.0;
    const double source=1001000.0/24;
    unsigned generated=0,held=0;
    for(int n=0;n<6000;++n)
    {
      const double target=origin+n*period;
      const double jitter=(n%3-1)*1500.0;
      const double at=clock.Sample(target+jitter,origin,fps,1,false,false);
      assert(std::abs(at-target)<.01);
      const auto tick=clock.tick;
      assert(clock.Sample(target+jitter+100,origin,fps,1,false,false)==at);
      assert(clock.tick==tick);
      const double pair=origin+std::floor(n*24.0/60+1e-8)*source;
      const float phase=AM9::MVCPhase(at,pair,source);
      assert(phase>=0.f && phase<=1.f);
      assert(AM9::MVCPairDue(pair,at));
      assert(!AM9::MVCPairDue(pair+source,at));
      if(phase>.025f && phase<.999f)++generated;
      if(phase>=.999f)++held;
    }
    assert(generated==4800 && held==0);
    const auto before=clock.tick;
    const double previous=clock.pts;
    assert(clock.Sample(previous+period*10,origin,fps,1,true,false)==previous);
    assert(clock.tick==before);
    const double after=clock.Sample(previous+period*6,origin,fps,1,false,false);
    assert(std::abs(after-previous-period*6)<.01 && clock.tick==before+6);
    // Start between two refreshes. Microseconds of jitter around half a
    // period must not alternate repeated and skipped ticks. The clock also
    // drifts, jumps by a fractional refresh, and never moves backwards.
    for(const double offset:{-.5,-.25,0.,.25,.5})
      for(const double drift:{-20e-6,0.,20e-6})
      {
        AM9::MVCClock shifted;
        shifted.Sample(origin,origin,fps,1,false,true);
        double last=origin;
        unsigned repeated=0,skipped=0,corrections=0;
        for(int n=-20;n<36000;++n)
        {
          const double jump=n>=18000?1.5:0.;
          const double jitter=((n*7919)%401-200)*1.5;
          const double at=shifted.Sample(origin+(n+offset+jump)*period*(1.+drift)+jitter,
                                         origin,fps,1,false,false);
          const double delta=(at-last)/period;
          assert(delta>-.01);
          if(n>2 && std::abs(n-18000)>5)
          {
            if(delta<.5)++repeated;
            else if(delta>1.5)++skipped;
            assert(std::abs(at-(origin+(n+offset+jump)*period*(1.+drift)))<period);
          }
          else if(n>17990 && std::abs(delta-1.)>.5)++corrections;
          last=at;
        }
        assert(repeated+skipped<=1 && corrections<=2);
      }
    std::cout<<"MVC half-refresh offsets, drift and clock jump stay locked"<<std::endl;
    // Replay a decoder with the measured deficit (116 pairs in 5 s).
    // Compare the old per-pair inference gate to a real six-pair preroll.
    for(const double rate:{23.976,23.2})
    {
      for(bool prime:{false,true})
      {
        AM9::MVCClock replay;
        unsigned expired=0,intermediate=0;
        for(int n=0;n<300;++n)
        {
          const double t=n*period;
          const double sample=replay.Sample(t,0,fps,1,false,false);
          const double elapsed=t+(prime?5.0e6/rate:0.0);
          const int available=static_cast<int>(std::floor((elapsed-(prime?0.:36000.))*rate/1.e6));
          const int desired=static_cast<int>(std::floor((sample+1000.)/source));
          const int index=std::min(desired,available);
          const double pts=index*source;
          if(index<0 || sample>pts+source+1000.)++expired;
          else if(AM9::MVCPhase(sample,pts,source)>.025f)++intermediate;
        }
        if(prime)assert(expired==0 && intermediate==240);
        else assert(expired>100);
        std::cout<<"MVC 5s rate="<<rate<<" primed="<<prime
                 <<" expired="<<expired<<" intermediate="<<intermediate<<std::endl;
      }
    }
    // Decoding times measured on the box: one light pair, then two heavy
    // ones, the last of which is not a reference. The scene changes the load
    // every ten seconds. The compressed buffer holds 30 or 96 pictures.
    for(const int queued:{30,96})
      for(const bool skipping:{false,true})
      {
        const double scene[]={1.,1.03,.97,1.06,.9,.9,1.04,1.};
        AM9::MVCSkip skip;
        AM9::MVCClock replay;
        std::vector<int> fed;
        std::vector<std::pair<int,int>> pairs;
        size_t decoded=0;
        int packet=0,newest=-1,skips=0,longest=1;
        double ready=2.e5,last=0.,begin=-1.;
        bool awaited=false,before=false;
        unsigned ticks=0,late=0;
        for(double t=0;t<80.e6;t+=1000.)
        {
          const bool visible=begin>=0.;
          const double shown=t-begin;
          for(int burst=0;fed.size()<decoded+queued && burst<3;++burst)
          {
            if(skipping && packet%3==2 &&
               skip.Take(packet*source,std::max(0,newest)*source,
                         visible?newest*source-shown:5.*source,source)){++skips;++packet;continue;}
            fed.push_back(packet++);
          }
          // Backpressure: the renderer accepts five pairs ahead of the clock.
          if(decoded<fed.size() && (!visible || newest*source<shown+5.*source))
          {
            if(t<ready)awaited=true;
            else
            {
              const int next=fed[decoded++];
              const bool spans=skip.Crossed(newest*source,next*source);
              if(newest>=0)
              {
                assert(next-newest==1 || (spans && next-newest==2));
                longest=std::max(longest,next-newest);
                pairs.emplace_back(newest,next);
                skip.Decoded(t-last,awaited && before,source);
              }
              before=awaited;
              awaited=false;
              last=t;
              newest=next;
              if(!visible && newest>=6)begin=t;
              // The decoder stops once eight pairs wait for the renderer.
              ready=std::max(t-8*45000.,ready)+(next%3?52000.:28000.)*scene[int(t/10.e6)];
            }
          }
          if(visible && std::floor(shown/period)!=std::floor((shown-1000.)/period))
          {
            const double at=replay.Sample(shown,0.,fps,1,false,false);
            int k=int(pairs.size())-1;
            while(k>=0 && !AM9::MVCPairDue(pairs[k].first*source,at))--k;
            if(k<0)continue;
            ++ticks;
            late+=at>pairs[k].second*source+1000.;
          }
        }
        std::cout<<"MVC slow decoder queued="<<queued<<" skipping="<<skipping<<" held="
                 <<300.*late/ticks<<"/300 skipped="<<skips<<" of "<<packet<<std::endl;
        assert(ticks>4700);
        if(!skipping)assert(late>ticks*.9 && !skips);
        else assert(late<ticks*(queued>30?.2:.005) && skips<packet/20 && longest==2);
      }
    {
      // Never two neighbours, never the first pictures, nothing without need.
      AM9::MVCSkip skip;
      assert(!skip.Take(0.,0.,0.,source) && !skip.Take(source*7,0.,0.,source));
      assert(!skip.Take(source*9,source*8,6.*source,source));
      assert(skip.Take(source*9,source*8,0.,source));
      assert(!skip.Take(source*10,source*8,-1.e6,source));
      assert(skip.Take(source*11,source*8,-1.e6,source));
      // Close to the reserve the next one waits for four periods.
      assert(!skip.Take(source*14,source*13,source*1.5,source));
      assert(skip.Take(source*15,source*14,source*.5,source));
      assert(!skip.Crossed(0.,source*9) && skip.Crossed(source*8,source*10));
      assert(!skip.Crossed(source*8,source*10) && skip.Crossed(source*10,source*12));
      // The packets ahead of this one lose time: a full lead is not enough.
      for(int k=0;k<300;++k)skip.Decoded(source*1.1,true,source);
      assert(std::abs(skip.Pace()-source*1.1)<100.);
      assert(!skip.Take(source*40,source*39,source*4.9,source));
      assert(skip.Take(source*70,source*39,source*4.9,source));
      skip.Clear();
      assert(std::abs(skip.Pace()-source*1.1)<100. && !skip.Crossed(0.,source*100));
      for(int k=0;k<300;++k)skip.Decoded(source*2.,false,source);
      assert(skip.Pace()<source);
      AM9::MVCPresented shown;
      double at=0.;
      assert(!shown.Read(3,at));
      shown.Publish(3,1234.6);
      assert(shown.Read(3,at) && at==1235. && !shown.Read(4,at));
    }
    // Seek resets the origin and pauses freeze the chosen source time.
    assert(clock.Sample(origin-5000000,origin-5000000,fps,2,false,true)==origin-5000000);
    assert(AM9::MVCPhase(origin-1000,origin,source)==0.f);
    assert(AM9::MVCPhase(origin+source*2,origin,source)==1.f);
    std::cout<<"MVC display-clock 6000 ticks, 4800 interpolations, no obsolete phases"<<std::endl;
    // Source pairs become ready in bursts, not at display cadence. Buffer
    // normal decode/NPU latency; after a temporary stall, retain the
    // endpoint and select only the pair that covers the current clock.
    int latest=-1,active=-1,skips=0,under=0;
    for(int n=0;n<6000;++n)
    {
      const double now=n*period;
      const double wall=now+120000.0;
      while(latest<2401)
      {
        const int next=latest+1;
        const double readyAt=next*source+source+35000.0+(next%5)*2000.0+
                             (next>=600 && next<604?210000.0:0.0);
        if(readyAt>wall)break;
        latest=next;
      }
      int best=active;
      for(int k=active+1;k<=latest && AM9::MVCPairDue(k*source,now);++k)best=k;
      if(best>active+1)skips+=best-active-1;
      active=best;
      assert(active>=0);
      const auto phase=AM9::MVCPhase(now,active*source,source);
      if(now>active*source+source+1000.0){++under;assert(phase==1.f);}
      if(n>1550)
        assert(std::abs(now-(active*source+double(phase)*source))<1500.0);
    }
    assert(under>0 && under<30 && skips>0 && skips<8);
    std::cout<<"MVC burst/stall simulation: held="<<under<<" obsolete pairs="<<skips<<std::endl;
  }
  Edge264MvcFrame partial{};
  assert(AM9::ViewIndex(partial,0,false)==-1);
  uint8_t sample=1;
  for (auto& plane:partial.views[0].planes) plane=&sample;
  for (bool reverse:{false,true})
    for (int eye:{0,1})
      assert(AM9::ViewIndex(partial,eye,reverse)==0);
  for (auto& plane:partial.views[1].planes) plane=&sample;
  for (bool reverse:{false,true})
    for (int eye:{0,1})
      assert(AM9::ViewIndex(partial,eye,reverse)==(eye^int(reverse)));
  assert(AM9::AdlaMode(1,23.976,true,true)==4);
  assert(AM9::AdlaMode(1,24,false,true)==3);
  assert(AM9::AdlaMode(1,24,false,false)==0);
  assert(AM9::AdlaMode(2,23.976,true,true)==3);
  assert(AM9::AdlaMode(2,25,true,true)==3);
  assert(AM9::AdlaMode(2,24,true,false)==0);
  assert(AM9::AdlaMode(2,29.97,true,true)==0);
  assert(AM9::AdlaAspect(3840,540,2)==AM9::AdlaAspect(3840,1080,2));
  assert(AM9::AdlaAspect(3840,540,2)==AM9::AdlaAspect(1920,1080,1));
  for (int h:{1080,2160})
    for (bool reverse:{false,true})
    {
      AM9::Image src,dst;
      Bytes in[3],out[3];
      for (int k=0;k<3;++k)
      {
        const int w=1920>>(k!=0), rows=(h/2)>>(k!=0);
        src.stride[k]=w+16;
        dst.stride[k]=2*w+32;
        in[k].resize(2*rows*src.stride[k]);
        out[k].resize(rows*dst.stride[k]);
        src.plane[k]=in[k].data();
        dst.plane[k]=out[k].data();
        for (int y=0;y<2*rows;++y)
          std::fill_n(src.plane[k]+y*src.stride[k],w,1+k*2+y/rows);
      }
      assert(!AM9::PackTAB(src,dst,1920,h-2,reverse));
      assert(AM9::PackTAB(src,dst,1920,h,reverse));
      for (int k=0;k<3;++k)
      {
        const int w=1920>>(k!=0), rows=(h/2)>>(k!=0);
        for (int y=0;y<rows;++y)
          for (int x=0;x<dst.stride[k];++x)
            assert(out[k][y*dst.stride[k]+x]==(x>=2*w?0:1+k*2+((x>=w)!=reverse)));
      }
    }
  assert(AM9::CadenceMatch(48000.0/1001,AM9::Target(24000.0/1001,true)));
  assert(!AM9::CadenceMatch(48.0,AM9::Target(24000.0/1001,true)));
  assert(!AM9::CadenceMatch(60.0,AM9::Target(24.0,true)));
  for (auto fps:{24000.0/1001,24.0,25.0,30000.0/1001,30.0})
  {
    for(bool doubled:{false,true})
    {
      const auto target=AM9::Target(fps,doubled);
      double next=0;
      int frames=0;
      for (int i=0;i<2400;++i)
      {
        double end=std::round((i+1)*1000.0/fps)*1000;
        while (AM9::Due(next,end))
        {
          next+=1000000.0/target;
          ++frames;
        }
      }
      assert(frames==std::lround(2400*target/fps));
      if(doubled)
      {
        assert(frames==4800);
        AM9::MVCClock clock;
        const double period=1000000.0/target, source=1000000.0/fps;
        for(int n=0;n<4800;++n)
        {
          const double t=n*period;
          const double pair=std::round((n/2)*source/1000.0)*1000.0;
          const double end=std::round((n/2+1)*source/1000.0)*1000.0;
          const auto sample=clock.Sample(t+(n%3-1)*1500.0,0,target,1,false,false);
          assert(AM9::MVCPairDue(pair,sample));
          assert(!AM9::MVCPairDue(end,sample));
          const float phase=AM9::MVCPhase(sample,pair,end-pair);
          if(n%2)assert(std::abs(phase-.5f)<.03f);
          else assert(phase<.025f);
        }
      }
      std::cout<<fps<<" to "<<target<<" : "<<frames<<" frames\n";
    }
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
  for (bool annex:{false,true})
  {
    Bytes config=cfg;
    if (annex)
    {
      config.clear();
      for (int i=0;i<4;++i)
      {
        config.insert(config.end(),{0,0,0,1});
        config.insert(config.end(),nal[i].begin(),nal[i].end());
      }
    }
    AM9::MVC mvc;
    assert(mvc.Open(config.data(),config.size(),annex));
    for (int pass=0;pass<2;++pass)
    {
      const unsigned before=mvc.extensions;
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
        if (annex)
        {
          if (i%2) packet.push_back(0);
          packet.insert(packet.end(),{0,0,1});
          packet.insert(packet.end(),nal[i].begin(),nal[i].end());
        }
        else pack(packet,nal[i],4);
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
      assert(mvc.subsets && mvc.extensions-before==32 && !mvc.rejected);
      mvc.Reset();
    }
  }
  {
    // Drop every access unit that neither view references. The remaining
    // pictures of both eyes must be bit exact.
    std::vector<Bytes> units[2];
    Bytes annex,avcc;
    for(size_t i=4;i<nal.size();++i)
    {
      annex.insert(annex.end(),start.begin(),start.end());
      annex.insert(annex.end(),nal[i].begin(),nal[i].end());
      pack(avcc,nal[i],4);
      if((nal[i][0]&31)!=20)continue;
      units[0].push_back(std::move(annex));
      units[1].push_back(std::move(avcc));
      annex.clear();
      avcc.clear();
    }
    std::map<int64_t,uint64_t> full;
    for(const bool skipping:{false,true})
    {
      AM9::MVC mvc;
      assert(mvc.Open(cfg.data(),cfg.size(),false));
      AM9::MVCUnits scan[2];
      size_t compared=0,dropped=0;
      auto read=[&] {
        for(;!mvc.ready.empty();mvc.Pop())
        {
          const auto& f=mvc.ready.front();
          uint64_t hash=1469598103934665603ull;
          for(int v=0;v<2;++v)
            for(int c=0;c<3;++c)
              for(int y=0;y<(c?f.height_C:f.height_Y);++y)
                for(int x=0;x<(c?f.width_C:f.width_Y);++x)
                  hash=(hash^f.views[v].planes[c][y*(c?f.stride_C:f.stride_Y)+x])*1099511628211ull;
          if(!skipping)full[f.views[0].pts]=hash;
          else{assert(full.at(f.views[0].pts)==hash);++compared;}
        }
      };
      for(size_t i=0;i<units[1].size();++i)
      {
        const bool free=scan[1].Disposable(units[1][i].data(),units[1][i].size(),4);
        assert(free==scan[0].Disposable(units[0][i].data(),units[0][i].size(),0));
        if(free && skipping){++dropped;continue;}
        assert(mvc.Feed(units[1][i].data(),units[1][i].size(),int64_t(i)));
        read();
      }
      assert(mvc.End());
      read();
      if(skipping)
      {
        std::cout<<"MVC skipped "<<dropped<<" of "<<units[1].size()<<" access units, "
                 <<compared<<" remaining stereo pairs bit exact"<<std::endl;
        assert(dropped>units[1].size()/3 && compared==units[1].size()-dropped);
      }
      else assert(full.size()==units[1].size());
    }
    // The parameter sets repeated in front of every picture, as on Blu-ray,
    // do not prevent it. Their first copy and any new content do.
    AM9::MVCUnits repeated;
    Bytes sets;
    for(int k=0;k<4;++k)pack(sets,nal[k],4);
    size_t free=0;
    for(size_t i=0;i<units[1].size();++i)
    {
      Bytes unit=sets;
      unit.insert(unit.end(),units[1][i].begin(),units[1][i].end());
      free+=repeated.Disposable(unit.data(),unit.size(),4);
    }
    assert(free==125);
    std::cout<<"MVC units "<<repeated.Summary()<<std::endl;
    // One view alone, a truncated size and a reference must all be kept.
    const uint8_t lone[]={0,0,0,2,1,9}, cut[]={0,0,0,9,1,9};
    const uint8_t both[]={0,0,0,2,1,9,0,0,0,2,20,9}, ref[]={0,0,0,2,1,9,0,0,0,2,0x34,9};
    const uint8_t base[]={0,0,0,2,0x21,9,0,0,0,2,20,9}, idr[]={0,0,0,2,5,9,0,0,0,2,20,9};
    AM9::MVCUnits unit;
    assert(unit.Disposable(both,sizeof both,4));
    assert(!unit.Disposable(lone,sizeof lone,4) && !unit.Disposable(cut,sizeof cut,4));
    assert(!unit.Disposable(ref,sizeof ref,4) && !unit.Disposable(base,sizeof base,4));
    assert(!unit.Disposable(idr,sizeof idr,4));
    assert(!unit.Disposable(nullptr,0,4) && !unit.Disposable(both,sizeof both,0));
    // Two picture parameter sets alternate without hiding a change of either.
    const auto pps=[&](uint8_t id,uint8_t value){
      const uint8_t p[]={0,0,0,3,0x68,id,value,0,0,0,2,1,9,0,0,0,2,20,9};
      return unit.Disposable(p,sizeof p,4);
    };
    assert(!pps(0x80,1) && !pps(0x40,1) && pps(0x80,1) && pps(0x40,1));
    assert(!pps(0x80,2) && pps(0x80,2) && pps(0x40,1));
    unit.Reset();
    assert(!pps(0x40,1));
  }
}
