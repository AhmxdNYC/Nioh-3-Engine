// differential driver: same random feeds through padlat::Matcher (base vs split Resolve), prints full state
// Build twice (base header dir vs split header dir): g++ -O2 -std=c++17 -I<dir with padlat_core.h> padlat_resolve_diff.cpp; outputs must be byte-identical (#160185).
#include "padlat_core.h"
#include <cstdio>
#include <random>
using namespace padlat;
static uint64_t H(const Hist& h){uint64_t x=1469598103934665603ull;for(int i=0;i<Hist::kBins;++i){x^=h.b[i]+i;x*=1099511628211ull;}return x^h.n;}
static void Dump(const Matcher& m,int step){
  const Window& w=m.win; double s1=0,s2=0,s3=0,s4=0; for(double v:w.inPresent)s1+=v; for(double v:w.inGpu)s2+=v; for(double v:w.inPresentButtons)s3+=v; for(double v:w.poll)s4+=v;
  printf("%d ev%u b%u t%u s%u m%u u%u g%u ip%zu/%.6f ig%zu/%.6f ib%zu/%.6f po%zu/%.6f | T %llu %llu %llu %llu | pend%zu C%zu L%zu W%zu P%zu pr%zu gpu%zu | %llx %llx %llx %llx",
   step,w.events,w.buttons,w.triggers,w.sticks,w.matched,w.unmatched,w.gpuMissing,w.inPresent.size(),s1,w.inGpu.size(),s2,w.inPresentButtons.size(),s3,w.poll.size(),s4,
   (unsigned long long)m.totEvents,(unsigned long long)m.totMatched,(unsigned long long)m.totUnmatched,(unsigned long long)m.totGpuMissing,
   m.pend.size(),m.C.size(),m.L.size(),m.W.size(),m.P.size(),m.pres.size(),m.gpu.size(),
   (unsigned long long)H(m.hPresent),(unsigned long long)H(m.hGpu),(unsigned long long)H(m.hPresentButtons),(unsigned long long)H(m.hPoll));
  for(auto& e:m.pend) printf(" [%lld %u %lld %llu]",(long long)e.t,e.cls,(long long)e.present,(unsigned long long)e.fence);
  printf("\n");
}
int main(){
  for(int seed=1;seed<=400;++seed){
    std::mt19937_64 r(seed);
    static Matcher m; m=Matcher{}; m.freq=10000000;
    const int mode=seed%4; // 0 full, 1 no present hook, 2 no gpu, 3 lossy/jittery
    int64_t t=1000; uint64_t fence=0;
    for(int f=0;f<600;++f){
      t+=160000+(int64_t)(r()%20000);
      int nIn=r()%3; for(int i=0;i<nIn;++i){ m.AddInput(InputRec{t+(int64_t)(r()%150000),1u,(uint32_t)(1+r()%7)}); }
      if(r()%2) m.AddInput(InputRec{t,2u,(uint32_t)(r()%7)});
      auto drop=[&]{return mode==3 && r()%10==0;};
      if(!drop()) m.AddStamp(t+20000,2); if(!drop()) m.AddStamp(t+30000,6); if(!drop()) m.AddStamp(t+40000,3); if(!drop()) m.AddStamp(t+60000,5);
      if(r()%17==0) m.AddStamp(t+(int64_t)(r()%160000),(int)(r()%7));
      ++fence;
      if(mode!=1 && !drop()) m.AddPresent(PresentRec{t+60000+(int64_t)(r()%(mode==3?4000000:30000)),fence});
      if(mode!=2 && !drop()) m.AddGpu(GpuRec{fence,t+90000+(int64_t)(r()%100000)});
      if(f%(1+seed%5)==0){ m.Resolve(t-(int64_t)(r()%300000),(int64_t)(seed%3==0?500000:5000000)); Dump(m,seed*1000+f); if(r()%7==0) m.win.Clear(); }
    }
    m.Resolve(t+100000000,1); Dump(m,seed*1000+999);
  }
}
