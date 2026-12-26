// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include <string.h>
namespace pbch {
namespace bits {
// TS 36.212 convolutional sub-block interleaving for 40 bits, nulls omitted.
// jth transmitted element of each 40-bit stream goes to position inter[j].
static const uint8_t inter[40]={
 9,25,17,1,33,13,29,21,5,37,11,27,19,3,35,15,31,23,7,39,
 8,24,16,0,32,12,28,20,4,36,10,26,18,2,34,14,30,22,6,38
};
// Output labels for transitions (old state <32, next state s).
// The other predecessor complements all three bits. Polynomials 6D,4F,57.
static const uint8_t label[64]={
 0,7,3,4,7,0,4,3,6,1,5,2,1,6,2,5,1,6,2,5,6,1,5,2,7,0,4,3,0,7,3,4,
 4,3,7,0,3,4,0,7,2,5,1,6,5,2,6,1,5,2,6,1,2,5,1,6,3,4,0,7,4,3,7,0
};
struct Work {
 int32_t soft[3][40];
 int32_t metric[2][64];
 uint32_t path[80][2];
};
static Work work;
static_assert(sizeof(Work)==1632,"Unexpected PBCH work size");
// Generate one LTE Gold chip, LSB first.
static inline uint32_t advance(uint32_t &a,uint32_t &b){
 const uint32_t c=(a^b)&1u;
 const uint32_t u=b^(b>>1);
 a=(a>>1)|(((a^(a>>3))&1u)<<30);
 b=(b>>1)|(((u^(u>>2))&1u)<<30);
 return c;
}
// Three repeated trellis passes approximate tail biting. Trace back the middle
// pass and require its first and last state to coincide.
static bool viterbi(uint32_t &data,uint16_t &check){
 memset(work.metric[0],0,sizeof(work.metric[0]));
 for(int t=0;t<120;t++){
  int k=t%40;
  int32_t a=work.soft[0][k],b=work.soft[1][k],c=work.soft[2][k];
  int32_t bm[8]={a+b+c,a+b-c,a-b+c,a-b-c,-a+b+c,-a+b-c,-a-b+c,-a-b-c};
  const int32_t *src=work.metric[t&1];int32_t *dst=work.metric[(t&1)^1];
  for(int block=0;block<2;block++){
   uint32_t picks=0;
   for(int j=0;j<32;j++){
    int s=block*32+j;
    int32_t x=bm[label[s]];
    int32_t v=src[s>>1]+x,w=src[(s>>1)+32]-x;
    if(w>=v){picks|=1u<<j;dst[s]=w;}else dst[s]=v;
   }
   if(t>=40)work.path[t-40][block]=picks;
  }
 }
 int state=0;
 for(int i=1;i<64;i++)if(work.metric[0][i]>work.metric[0][state])state=i;
 data=0;check=0;
 int end=-1;
 for(int t=79;t>=0;t--){
  if(t==39)end=state;
  if(t<24)data|=uint32_t(state&1)<<(23-t);
  else if(t<40)check|=uint16_t((state&1)<<(39-t));
  uint32_t pick=(work.path[t][state>>5]>>(state&31))&1u;
  state=(state>>1)|int(pick<<5);
 }
 return end==state;
}
static uint16_t crc24bits(uint32_t data){
 uint16_t r=0;
 for(int i=23;i>=0;i--){
  uint32_t m=((r>>15)^(data>>i))&1u;
  r=uint16_t((r<<1)^(m?0x1021u:0));
 }
 return r;
}
} // bits

// 480 pre-descrambling soft bits, positive for zero, one 10 ms frame.
// Normal cyclic prefix. Uses a shared work area, so do not call in parallel.
static bool decodeBits(const int16_t *llr,int pci,int ports,uint32_t &mib,int &quarter){
 if(!llr||pci<0||pci>503||(ports!=1&&ports!=2&&ports!=4))return false;
 const uint16_t mask=ports==4?0x5555u:ports==2?0xffffu:0u;
 uint32_t a=1,b=uint32_t(pci);
 for(int i=0;i<1600;i++)bits::advance(a,b);
 for(int q=0;q<4;q++){
  memset(bits::work.soft,0,sizeof(bits::work.soft));
  const int16_t *p=llr;
  for(int rep=0;rep<4;rep++)for(int stream=0;stream<3;stream++)for(int i=0;i<40;i++){
   int32_t x=*p++;
   bits::work.soft[stream][bits::inter[i]]+=bits::advance(a,b)?-x:x;
  }
  uint32_t data;uint16_t check;
  if(bits::viterbi(data,check)&&((bits::crc24bits(data)^mask)==check)&&(data>>21)<6u){
   mib=data;quarter=q;return true;
  }
 }
 return false;
}
} // pbch
