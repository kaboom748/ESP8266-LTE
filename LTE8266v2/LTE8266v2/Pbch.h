// SPDX-License-Identifier: GPL-3.0-or-later
// LTE FDD normal prefix, PBCH downlink, 4 antenna ports.
// Recover 72 central subcarriers using a fractional-bin DFT at 1.6 Msps.
#pragma once
#include "PbchBits.h"
namespace pbch {
struct C { int32_t a,b; };
static C cmulconj(C x,C y){return {x.a*y.a+x.b*y.b,x.b*y.a-x.a*y.b};}
static C add(C x,C y){return {x.a+y.a,x.b+y.b};}
static C sub(C x,C y){return {x.a-y.a,x.b-y.b};}
static C divc(C x,int n){return {x.a/n,x.b/n};}
static C grid[5][72],pilotH[6][12];
static int16_t soft[480];
static uint32_t step(uint32_t &a,uint32_t &b){
 unsigned bit=(a^b)&1;
 a=(a>>1)|(((a^(a>>3))&1)<<30);
 b=(b>>1)|(((b^(b>>1)^(b>>2)^(b>>3))&1)<<30);
 return bit;
}
static int offset(int p,int pci){
 const int off[6]={0,3,3,0,3,0};
 return (pci+off[p])%6;
}
static void pilots(int pci){
 for(int p=0;p<6;p++){
  int l=p<2?0:p<4?1:4;
  uint32_t a=1,b=1024*(15+l)*(2*pci+1)+2*pci+1;
  for(int j=0;j<1808;j++)step(a,b);
  for(int k=0;k<12;k++){
   int i=1-2*int(step(a,b));int q=1-2*int(step(a,b));
   pilotH[p][k]=cmulconj(grid[l][6*k+offset(p,pci)],{i,q});
  }
 }
}
static C smooth(int p,int pci,int k,int width){
 C result={};int total=0;
 for(int n=0;n<12;n++){
  int d=6*n+offset(p,pci)-k;
  int weight=max(0,width-abs(d));
  result.a+=pilotH[p][n].a*weight;result.b+=pilotH[p][n].b*weight;total+=weight;
 }
 return divc(result,total);
}
static C chan(int p,int pci,int k,int l,int width){
 C h=smooth(p,pci,k,width);
 if(l==0||p>=2)return h;
 C e=smooth(p+4,pci,k,width);
 return {((4-l)*h.a+l*e.a)/4,((4-l)*h.b+l*e.b)/4};
}
static void demap(int pci,int width){
 C v0={},p0={},q0={};int j=0;
 for(int l=0;l<4;l++)for(int k=0;k<72;k++){
  if(l<2 && k%3==pci%3)continue;
  int p=(j>>1)&1;
  C v=grid[l][k],hp=chan(p,pci,k,l,width),hq=chan(p+2,pci,k,l,width);
  if(!(j&1)){v0=v;p0=hp;q0=hq;}
  else{
   C u=add(cmulconj(v0,p0),cmulconj(hq,v));
   C w=sub(cmulconj(v,hp),cmulconj(q0,v0));
   int value[4]={u.a,u.b,w.a,w.b};
   for(int t=0;t<4;t++)soft[2*j-2+t]=constrain(value[t]/16,-16000,16000);
  }
  j++;
 }
}
static void dft(int pos){
 for(int l=0;l<5;l++){
  for(int i=0;i<72;i++){
   int k=i<36?i-36:i-35,d=(3*k+320)%320;
   int p=(320-k*l/2)%320; // Start l/6 sample early
   int a=0,b=0;
   for(int t=0;t<107;t++){
    wb::IQ x=wb::samples[pos+115+114*l+t];
    int co=lte::cs[p],si=lte::cs[(p+240)%320];
    a+=x.i*co+x.q*si;b+=x.q*co-x.i*si;
    p+=d;if(p>=320)p-=320;
   }
   grid[l][i]={a/128,b/128};
  }
 }
}
static bool readMib(lte::Hit h,uint32_t &mib,int &quarter){
 int pos=h.pos+(h.sf==5?8000:0);
 // A late second PSS can leave the preceding frame's PBCH at the left edge.
 if(pos+678>wb::N)pos-=2*lte::period;
 if(pos+113<0||pos+678>wb::N)return false;
 for(int delta=0;delta>=-2;delta--){
  dft(pos+delta);pilots(h.pci);
  for(int width:{18,42,1024}){
   demap(h.pci,width);yield();
   if(decodeBits(soft,h.pci,4,mib,quarter) && (mib>>21)<6 && !(mib&31))return true;
  }
 }
 return false;
}
}
