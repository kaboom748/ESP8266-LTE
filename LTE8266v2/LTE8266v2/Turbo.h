// SPDX-License-Identifier: GPL-3.0-or-later
// Integer PSS screening only. The ADC, PBCH and serial data stay at 160 MHz.
#pragma once
#include "Boost.h"
namespace turbo {
using namespace lte;
enum Mode { Normal, Fast, Check };
static Mode mode=Normal;
static bool armed=false;
static unsigned lastCause=0,localCount=0,peakCandidates=0;
static Dot bias[2];
static void init(){
 armed=wb::ready && wb::crcRom()==0x04d80e19 && uint32_t(g_phyFuns)==0x3fffc734u;
 for(unsigned r=0;r<2;r++){
  int i=0,q=0;
  for(auto a:ref[r]){i-=128*a.i;q-=128*a.q;}
  bias[r]={i,q,i,q};
 }
}

struct Report {
 unsigned windows,lo,hi,post,elapsed,baseline;
 const char *state;
 void send(unsigned seq) const {
  Serial.printf("TURBO %u %u %u %u %u %u %u %s\n",seq,windows,lo,hi,post,elapsed,baseline,state);
 }
};
constexpr unsigned batch=2000;
static_assert(period%batch==0,"whole PSS windows required");
// For each position use three bits for the possible roots. Four bits per
// position keep the indexing cheap and allow all 6000 hits to be retained.
static_assert(batch%8==0);
static uint32_t tags[batch/8];

// The original gate needs |corr|^2 > 15000*e. Round each absolute
// component UP in units of 32 and the scaled threshold down. At worst,
// |re| or |im| <= 128*7254 for these LUTs. All products fit in 32 bits.
static inline __attribute__((always_inline)) bool maybe(Dot d,int root,unsigned e){
 int re=d.ii+(root==2?-d.qq:d.qq),im=d.qi+(root==2?d.iq:-d.iq);
 unsigned a=(unsigned(re<0?-re:re)+31)>>5,b=(unsigned(im<0?-im:im)+31)>>5;
 return a*a+b*b>14*e+((83*e)>>7);
}
// LX106 has byte loads without sign extension. Offset both I and Q by 128
// for the hot inner loop and subtract the resulting template bias once.
static_assert(sizeof(IQ)==2);
static void flip(unsigned first){
 for(int k=0;k<2;k++){
  auto *p=reinterpret_cast<uint8_t*>(samples+first+k*period);
  for(unsigned i=0;i<2*(batch+L);i++)p[i]^=128u;
 }
}
static inline __attribute__((always_inline)) Dot mac(unsigned j,int root){
 const auto *x=reinterpret_cast<const uint8_t*>(samples+j);
 const Coeff *r=ref[root];
 int ii=bias[root].ii,qq=bias[root].qq,qi=bias[root].qi,iq=bias[root].iq;
 for(int n=0;n<L;n++){
  int i=x[n*2],q=x[n*2+1],u=r[n].i,v=r[n].q;
  ii+=i*u;qq+=q*v;qi+=q*u;iq+=i*v;
 }
 return {ii,qq,qi,iq};
}
static inline __attribute__((always_inline)) int mag(unsigned j){
 const auto *x=reinterpret_cast<const uint8_t*>(samples+j);
 int i=x[0]-128,q=x[1]-128;
 return i*i+q*q;
}
static int IRAM_ATTR __attribute__((noinline,optimize("O2"))) screen(unsigned first){
 unsigned start=wb::now(),num=0;
 int e=0,f=0;
 for(unsigned j=first;j<first+L;j++){
  e+=mag(j);f+=mag(j+period);
 }
 for(unsigned j=first;j<first+batch;j++){
  if((j&127)==0 && wb::now()-start>30000000u)return -1;
  unsigned bits=0;
  Dot d=mac(j,0);
  if(maybe(d,0,e)&&maybe(mac(j+period,0),0,f)){bits=1;num++;}
  d=mac(j,1);
  bool a=maybe(d,1,e),b=maybe(d,2,e);
  if(a||b){
   Dot t=mac(j+period,1);
   if(a&&maybe(t,1,f)){bits|=2;num++;}
   if(b&&maybe(t,2,f)){bits|=4;num++;}
  }
  if(bits)tags[(j-first)>>3]|=bits<<(4*((j-first)&7));
  e+=mag(j+L)-mag(j);
  f+=mag(j+period+L)-mag(j+period);
 }
 return int(num);
}

// No serial, flash, SDK or floating-point operations between enter and leave.
static int IRAM_ATTR __attribute__((noinline)) window(wb::Boost &b,unsigned first){
 using namespace wb;
 const unsigned ps=xt_rsil(15);
 if(T1C||(TEIE&TEIE1)){b.stage=6;xt_wsr_ps(ps);return -3;}
 const unsigned mac=rd(MAC);
 wr(MAC,0);
 int count=-1;
 if(b.enter()){
  b.stage=7;
  count=screen(first);
  if(!b.profile()){b.stage=8;count=-1;}
 }
 const bool restored=b.leave();
 wr(MAC,mac);
 if(!restored||rd(MAC)!=mac){b.stage=9;count=-2;}
 xt_wsr_ps(ps);
 return count;
}

static void evaluate(Hit &h,Hit &weak,unsigned tag){
 const int root=tag>>14,j=tag&0x3fff;
 int e=0,f=0;
 for(int n=j;n<j+L;n++){
  e+=power(samples[n]);f+=power(samples[n+period]);
 }
 Dot d=dot(samples+j,ref[root?1:0]);
 consider(h,weak,j,root,score(d,root,e),f);
}
static bool equalHit(const Hit& a,const Hit& b){
 return a.pos==b.pos && a.root==b.root && a.pci==b.pci && a.sf==b.sf &&
        a.a==b.a && a.b==b.b && a.u==b.u && a.v==b.v && a.metric==b.metric;
}
// FRC2 runs twice as fast during the PLL boost. Remove its extra ticks.
static unsigned microsSince(unsigned start,unsigned fast=0){
 return unsigned((uint64_t(2u*(T2V-start)-fast)*8u+2)/5u);
}
static Hit search(Hit &weak,Report &r){
 Serial.flush();
 Hit h={},weak160={},base={};
 if(mode==Check){
  unsigned t=T2V;
  base=detect(weak160);
  r.baseline=microsSince(t);
 }
 bool good=armed,local=false;
 const unsigned start=T2V;
 unsigned fastTicks=0;
 for(unsigned j=114;good&&j<114+period;j+=batch){
  wb::Boost b={};
  memset(tags,0,sizeof tags);
  flip(j);
  int count=window(b,j);
  flip(j);
  fastTicks+=b.fastTicks;
  r.post=b.post.cpuKHz();
  if(count<0){
   lastCause=b.stage;
   good=false;
   if(count==-2){armed=false;wb::ready=false;return {};}
   // Timer busy before any PLL change. Recover on the next capture.
   if(count==-3){local=true;localCount++;}
   break;
  }
  unsigned khz=b.diff.cpuKHz();
  if(!r.windows||khz<r.lo)r.lo=khz;
  if(khz>r.hi)r.hi=khz;
  r.windows++;
  if(unsigned(count)>peakCandidates)peakCandidates=count;
  for(unsigned i=0;i<batch/8;i++){
   unsigned word=tags[i];
   for(unsigned pos=j+8*i;word;word>>=4,pos++){
    if(word&1)evaluate(h,weak,pos);
    if(word&2)evaluate(h,weak,pos|0x4000);
    if(word&4)evaluate(h,weak,pos|0x8000);
   }
   if((i&31)==31&&count>128)yield();
  }
  yield();
 }
 if(good&&h.pos)secondary(h);
 r.elapsed=microsSince(start,fastTicks);
 r.state="OK";
 if(!good||mode==Check){
  if(mode!=Check){
   unsigned t=T2V;
   base=detect(weak160);
   r.baseline=microsSince(t);
  }
  if(local)r.state="LOCAL";
  else if(!good){r.state="FALLBACK";armed=false;}
  else if(!equalHit(h,base)||!equalHit(weak,weak160)){r.state="MISMATCH";armed=false;lastCause=10;}
  else r.state="CHECK";
  h=base;weak=weak160;
 }
 return h;
}
} // namespace turbo
