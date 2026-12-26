// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Tables.h"
namespace lte {
using wb::IQ; using wb::samples;
constexpr int period=8000, L=107;
// Roots 29 and 34 are exact conjugates in the time-domain LUT.
// Widen the two independent templates once for signed halfword loads.
struct Coeff { int16_t i,q; };
static Coeff ref[2][L];
static int8_t cs[320];
static float energy[3];
static int s[31],c[31],z[31];
static void init(){
 memcpy_P(cs,cosTable,320);
 for(int i=0;i<2;i++)for(int n=0;n<L;n++){
  int j=2*(i*L+n);
  Coeff a={int8_t(pgm_read_byte(pssWave+j)),int8_t(pgm_read_byte(pssWave+j+1))};
  ref[i][n]=a;energy[i]+=a.i*a.i+a.q*a.q;
 }
 energy[2]=energy[1];
 s[4]=c[4]=z[4]=1;
 for(int i=0;i<26;i++){
  s[i+5]=s[i]^s[i+2];c[i+5]=c[i]^c[i+3];z[i+5]=z[i]^z[i+1]^z[i+2]^z[i+4];
 }
}
// Reject DC, translate the measured residual crystal offset, mild LPF.
static int clip(int a){return a<-127?-127:a>127?127:a;}
static void clean(int hz){
 int mi=0,mq=0;
 for(auto a:samples){mi+=a.i;mq+=a.q;}
 mi=mi*32/wb::N;mq=mq*32/wb::N;
 int p=0,rem=0;
 const int whole=hz/5000,frac=hz-whole*5000;
 for(auto &a:samples){
  int i=a.i*32-mi,q=a.q*32-mq;
  mi+=i/32;mq+=q/32;
  int co=cs[p],si=cs[p<80?p+240:p-80];
  a={int8_t(clip((i*co+q*si)/4096)),int8_t(clip((q*co-i*si)/4096))};
  p+=whole;rem+=frac;
  if(rem<0){rem+=5000;--p;}else if(rem>=5000){rem-=5000;++p;}
  if(p>=320)p-=320;else if(p<0)p+=320;
 }
 IQ a=samples[0];
 for(int j=1;j<wb::N-1;j++){
  IQ b=samples[j],d=samples[j+1];
  // Exact truncation by 6 for |x| <= 762.
  samples[j]={int8_t((a.i+4*b.i+d.i)*683/4096),int8_t((a.q+4*b.q+d.q)*683/4096)};
  a=b;
 }
}
struct Hit {int pos,root,pci,sf;float a,b,u,v,metric;};
struct Bin{int32_t i,q;};
static inline float norm2(int a,int b){return float(a)*a+float(b)*b;}
static void spectrum(Bin *out,int pos,float phase){
 // 15 kHz / 1.6 MHz = 3/320. Forward DFT on the 62 occupied bins.
 for(int l=0;l<62;l++){
  int k=l<31?l-31:l-30,step=(320+k*3)%320;
  int re=0,im=0,p=(320+int(roundf(k*phase)))%320;
  for(int n=0;n<L;n++){
   IQ a=samples[pos+n];int co=cs[p],si=cs[(p+240)%320];
   re+=co*a.i+si*a.q;im+=co*a.q-si*a.i;
   p+=step;if(p>=320)p-=320;
  }
  out[l]={re,im};
 }
}
static float refine(int pos,int root);
static void secondary(Hit &h,bool fine=false){
 Bin A[62],B[62];
 spectrum(A,h.pos-114,fine?refine(h.pos,h.root):0);
 spectrum(B,h.pos+period-114,fine?refine(h.pos+period,h.root):0);
 float ea=0,eb=0;
 for(int l=0;l<62;l++){
  ea+=norm2(A[l].i,A[l].q);
  eb+=norm2(B[l].i,B[l].q);
 }
 float best=0;
 for(int id=0;id<168;id++){
  int t=id/30,q=(id+t*(t+1)/2)/30,r=id+q*(q+1)/2;
  int m0=r%31,m1=(m0+r/31+1)%31;
  for(int parity=0;parity<2;parity++){
   int x=parity?m1:m0,y=parity?m0:m1;
   int ai=0,aq=0,bi=0,bq=0;
   for(int n=0;n<31;n++){
    int ce=c[(n+h.root)%31],co=c[(n+h.root+3)%31];
    int sx=s[(n+x)%31],sy=s[(n+y)%31];
    int signs[4]={1-2*(sx^ce),1-2*(sy^co^z[(n+x%8)%31]),
                  1-2*(sy^ce),1-2*(sx^co^z[(n+y%8)%31])};
    for(int j=0;j<2;j++){
     int l=n*2+j;
     ai+=signs[j]*A[l].i;aq+=signs[j]*A[l].q;
     bi+=signs[j+2]*B[l].i;bq+=signs[j+2]*B[l].q;
    }
   }
   float u=norm2(ai,aq)/(62*ea+1),v=norm2(bi,bq)/(62*eb+1);
   if(u+v>best){best=u+v;h.u=sqrtf(u);h.v=sqrtf(v);h.pci=3*id+h.root;h.sf=parity*5;}
  }
 }
}
static inline int power(IQ a){return a.i*a.i+a.q*a.q;}
struct Dot { int ii,qq,qi,iq; };
static inline __attribute__((always_inline)) Dot dot(const IQ *x,const Coeff *r){
 Dot d={};
 for(int n=0;n<L;n++){
  int i=x[n].i,q=x[n].q,u=r[n].i,v=r[n].q;
  d.ii+=i*u;d.qq+=q*v;d.qi+=q*u;d.iq+=i*v;
 }
 return d;
}
static inline float score(Dot d,int root,int e){
 int re=d.ii+(root==2?-d.qq:d.qq),im=d.qi+(root==2?d.iq:-d.iq);
 // LUT energies exceed 324000. This integer gate is below 0.048 * energy.
 if(int64_t(re)*re+int64_t(im)*im<=int64_t(e)*15000)return 0;
 return norm2(re,im)/(energy[root]*e+1);
}
static float refine(int pos,int root){
 float v[3];
 for(int n=0;n<3;n++){
  Dot d=dot(samples+pos+n-1,ref[root?1:0]);
  int a=d.ii+(root==2?-d.qq:d.qq),b=d.qi+(root==2?d.iq:-d.iq);
  v[n]=sqrtf(norm2(a,b));
 }
 float den=v[0]-2*v[1]+v[2];
 float delta=den<0?.5f*(v[0]-v[2])/den:0;
 // SSS starts 114 + 1/6 samples before PSS. 3 LUT steps/sample/bin.
 return .5f-3*constrain(delta,-.5f,.5f);
}
static void consider(Hit &main,Hit &weak,int j,int root,float a,int f){
 if(a<=.048f)return;
 float b=score(dot(samples+j+period,ref[root?1:0]),root,f);
 if(b<=.048f)return;
 Hit &h=min(a,b)>.078f?main:weak;
 float m=a+b+min(a,b);
 if(m>h.metric||(m==h.metric&&root<h.root))h={j,root,-1,-1,sqrtf(a),sqrtf(b),0,0,m};
}
static Hit __attribute__((optimize("O2"))) detect(Hit &weak){
 Hit h={};
 int e=0,f=0;
 for(int n=114;n<114+L;n++){e+=power(samples[n]);f+=power(samples[n+period]);}
 for(int j=114;j<114+period;j++){
  Dot r=dot(samples+j,ref[0]);
  consider(h,weak,j,0,score(r,0,e),f);
  Dot t=dot(samples+j,ref[1]);
  consider(h,weak,j,1,score(t,1,e),f);
  consider(h,weak,j,2,score(t,2,e),f);
  e+=power(samples[j+L])-power(samples[j]);f+=power(samples[j+period+L])-power(samples[j+period]);
  if((j&255)==0)yield();
 }
 if(h.pos)secondary(h);
 return h;
}
static bool strict(const Hit &h){
 return min(h.a,h.b)>.30f&&min(h.u,h.v)>.36f&&h.a+h.b>.85f&&h.u+h.v>.90f;
}
// Additional PBCH attempts, never sufficient on their own to declare SYNC.
static bool trial(const Hit &h){
 return h.pci>=0&&h.a+h.b>.70f&&min(h.u,h.v)>.20f&&h.u+h.v>.68f;
}
}

