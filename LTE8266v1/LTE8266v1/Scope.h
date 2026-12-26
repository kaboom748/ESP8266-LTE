// SPDX-License-Identifier: GPL-3.0-or-later
// Relative spectrum. 32 Hann-windowed 128 point DFTs across the capture.
#pragma once
namespace scope {
static float bins[128];
static int16_t tw[128];
static char hex[]="0123456789ABCDEF";
static void init(){
 for(int n=0;n<128;n++)tw[n]=int16_t(roundf(127*cosf(2*PI*n/128)));
}
static void send(unsigned seq){
 for(float &v:bins)v=0;
 int mi=0,mq=0;
 for(auto q:wb::samples){mi+=q.i;mq+=q.q;}
 mi/=wb::N;mq/=wb::N;
 for(int b=0;b<32;b++){
  auto *x=wb::samples+512*b;
  int16_t xi[128],xq[128];
  for(int n=0;n<128;n++){
   xi[n]=(x[n].i-mi)*(127-tw[n])/32;xq[n]=(x[n].q-mq)*(127-tw[n])/32;
  }
  // cos(t+pi)=-cos(t). Fold x[n+64] into x[n] without rounding.
  for(int n=0;n<64;n++){
   int a=xi[n],b=xq[n];
   xi[n]=a+xi[n+64];xi[n+64]=a-xi[n+64];
   xq[n]=b+xq[n+64];xq[n+64]=b-xq[n+64];
  }
  // Add the second radix-2 stage. Quadrants use (-i)^k.
  for(int n=0;n<32;n++){
   int ai=xi[n],aq=xq[n],bi=xi[n+32],bq=xq[n+32];
   int ci=xi[n+64],cq=xq[n+64],di=xi[n+96],dq=xq[n+96];
   xi[n]=ai+bi;xq[n]=aq+bq;
   xi[n+32]=ci+dq;xq[n+32]=cq-di;
   xi[n+64]=ai-bi;xq[n+64]=aq-bq;
   xi[n+96]=ci-dq;xq[n+96]=cq+di;
  }
  for(int k=0;k<128;k++){
   int r=0,i=0;
   int off=(k&3)*32;
   for(int n=0;n<32;n++){
    int t=(k*n)&127,c=tw[t],s=tw[(t+96)&127];
    r+=xi[n+off]*c+xq[n+off]*s;i+=xq[n+off]*c-xi[n+off]*s;
   }
   bins[k^64]+=float(r)*r+float(i)*i;
  }
  if((b&7)==7)yield();
 }
 char msg[257];float peak=1;
 for(float z:bins)peak=max(peak,z);
 for(int k=0;k<128;k++){
  int raw=int(roundf(-40*log10f(max(1.0f,bins[k])/peak)));
  int v=constrain(raw,0,255);
  msg[k*2]=hex[v/16];msg[k*2+1]=hex[v%16];
 }
 msg[256]=0;Serial.printf("PSD %u %s\n",seq,msg);
}
}
