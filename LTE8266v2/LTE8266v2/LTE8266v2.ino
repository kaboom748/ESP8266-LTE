// SPDX-License-Identifier: GPL-3.0-or-later
#include "Front.h"
#include "Detect.h"
#include "Pbch.h"
#include "Scope.h"
#include "Sweep.h"
#include "Turbo.h"
#include "Timebase.h"
static int fixedKHz=0, gain=34, cfo=19000;
static bool streaming=true;
static void iqSeries(int f,int g,int cycles,int count,bool web,int id,int trim){
  Serial.println(web?"OK SIQ":"OK BCCH 1500000");Serial.flush();
  for(int i=0;i<count;++i){
    if(id)crystal::capture(trim);
    const unsigned dt=wb::listen(f,g,cycles);
    if(dt<wb::N*cycles-110u||dt>wb::N*cycles+110u){
      Serial.printf("FAULT %d %u\n",f,dt);break;
    }
    const uint8_t *p=reinterpret_cast<const uint8_t*>(wb::samples);
    const unsigned crc=crystal::crc32(p,sizeof(wb::samples));
    if(id)crystal::header(id,crc);
    Serial.printf("IQ %d %d %d %d %u %u %08X\n",i,f,g,cycles,dt,sizeof(wb::samples),crc);
    Serial.write(p,sizeof(wb::samples));Serial.flush();
    delay(2+(i*7)%23);
    if(Serial.available()&&Serial.read()=='!')break;
  }
  Serial.println("END BCCH");Serial.flush();delay(id?2:60);
}
void setup(){
 Serial.begin(1500000);Serial.setDebugOutput(false);Serial.setTimeout(200);
 lte::init();scope::init();wb::begin();turbo::init();
 Serial.printf("\nLTE8266 v2 ready=%u cpu=%u\n",wb::ready,ESP.getCpuFreqMHz());
}
static void command(const char* s){
 using namespace sweep;
 if(!strcmp(s,"TSTAT")){
  Serial.printf("TSTAT %u %u %u %u\n",turbo::armed,turbo::lastCause,turbo::localCount,turbo::peakCandidates);
  return;
 }
 if(!strcmp(s,"STATUS")){
  Serial.println("BUILD 2.9");
  Serial.printf("LTE8266 v2 ready=%u cpu=%u run=%u freq=%d gain=%d cfo=%d\n",wb::ready,ESP.getCpuFreqMHz(),streaming,fixedKHz,gain,cfo);
  if(active)plan.describe(true);
  return;
 }
 int a[6];
 if(!strncmp(s,"TIQ",3)&&numbers(s+3,a,4)){
  if(streaming||active||!wb::ready||a[0]<1900000||a[0]>2200000||a[1]<0||a[1]>55||
     a[2]<1||abs(a[3])>2000000||ESP.getCpuFreqMHz()!=160){Serial.println("ERR TIQ");return;}
  iqSeries(a[0],a[1],100,1,true,a[2],a[3]);return;
 }
 if(!strncmp(s,"TREF",4)&&numbers(s+4,a,1)&&a[0]>0&&!streaming&&!active){
  crystal::probe(a[0]);return;
 }
 if(!strncmp(s,"TUTC",4)&&numbers(s+4,a,4)&&a[0]>0&&!streaming&&!active){
  crystal::setTime(a);return;
 }
 if((!strncmp(s,"BCCH",4)&&numbers(s+4,a,4))||(!strncmp(s,"SIQ",3)&&numbers(s+3,a,4))){
  if(streaming||active||!wb::ready||a[0]<1900000||a[0]>2200000||a[1]<0||a[1]>55||
    a[2]<100||a[2]>110||a[3]<1||a[3]>32){Serial.println("ERR BCCH");return;}
  iqSeries(a[0],a[1],a[2],a[3],s[0]=='S',0,0);return;
 }
 if(!strcmp(s,"STOP")){finish("STOP");streaming=false;}
 else if(!strcmp(s,"AUTO")){finish("STOP");streaming=true;fixedKHz=0;gain=34;cfo=19000;}
 else if(!strncmp(s,"SET",3)&&numbers(s+3,a,3)&&a[0]>=1900000&&a[0]<=2200000&&a[1]>=0&&a[1]<=55&&a[2]>=-60000&&a[2]<=60000){
  finish("STOP");fixedKHz=a[0];gain=a[1];cfo=a[2];streaming=true;
 }else if(((!strncmp(s,"SCAN",4)||!strncmp(s,"FAST",4))&&numbers(s+4,a,6))||
          (!strncmp(s,"CHECK",5)&&numbers(s+5,a,6))){
  Plan next={a[0],a[1],a[2],a[3],a[4],a[5],0};
  if(!next.valid()||!wb::ready){Serial.println("ERR scan");return;}
  finish("STOP");plan=next;active=true;
  turbo::mode=s[0]=='F'?turbo::Fast:s[0]=='C'?turbo::Check:turbo::Normal;
  fixedKHz=plan.low;gain=plan.gain;cfo=plan.hz;streaming=true;
 }else {Serial.println("ERR command");return;}
 crystal::clear();
 Serial.println("OK");
 if(active)plan.describe(false);
}
void loop(){
 // Commands take effect only between complete PSD / decision / PBCH records.
 static char line[80];
 static unsigned used=0;
 static bool bad=false;
 while(Serial.available()){
  int c=Serial.read();
  if(c=='\n'){
   if(bad)Serial.println("ERR line");
   else if(used){line[used]=0;command(line);}
   bad=false;used=0;return;
  }
  if(c=='\r')continue;
  if(used+1>=sizeof line||c<=0)bad=true;
  else line[used++]=char(c);
 }
 if(!streaming||!wb::ready){delay(crystal::started?1:20);return;}
 static unsigned seq=0;
 int f=fixedKHz?fixedKHz:((seq&1)?1990000:1955000);seq++;
 const unsigned cycles=sweep::active?101u:100u;
 unsigned dt=wb::listen(f,gain,cycles);
 if(dt<wb::N*cycles-110 || dt>wb::N*cycles+110){
  Serial.printf("FAULT %d %u\n",f,dt);
  if(sweep::active){streaming=false;sweep::finish("FAULT");}
  delay(500);return;
 }
 if(cycles==101)wb::resample101();
 scope::send(seq);
 lte::clean(cfo);
 const bool fast=sweep::active&&turbo::mode!=turbo::Normal;
 turbo::Report report={};
 lte::Hit weak={};auto h=fast?turbo::search(weak,report):lte::detect(weak);
 if(!wb::ready){
  streaming=false;Serial.printf("FAULT %d 0\n",f);sweep::finish("FAULT");return;
 }
 const bool strict=lte::strict(h);
 uint32_t mib=0;int quarter=0;
 bool haveMib=false;
 if(strict)haveMib=pbch::readMib(h,mib,quarter);
 else{
  // Keep the old SYNC threshold. Recheck weaker peaks with a fractional
  // timing correction. Only a complete CRC-checked PBCH may promote them.
  for(lte::Hit cand:{h,weak}){
   if(!cand.pos||cand.a+cand.b<=.70f)continue;
   lte::secondary(cand,true);
   if(lte::trial(cand)&&pbch::readMib(cand,mib,quarter)){
    h=cand;haveMib=true;break;
   }
  }
 }
 const bool valid=strict||haveMib;
 Serial.printf("%s %u %d %d %d %d %d %d %d %d %d %u\n",
 valid?"SYNC":"MISS",seq,f,valid?h.pci:-1,valid?h.sf:-1,h.root,h.pos,
 int(h.a*1000),int(h.b*1000),int(h.u*1000),int(h.v*1000),dt);
 if(haveMib){
   const int rb[]={6,15,25,50,75,100};
   Serial.printf("MIB %u %d %d %d %u %06X 4\n",seq,f,h.pci,rb[mib>>21],((mib>>10)&255)*4+quarter,mib);
   if(!strict)Serial.printf("RECOVER %u %d %d\n",seq,f,h.pci);
 }
 if(fast)report.send(seq);
 if(sweep::active){
  if(++sweep::plan.done==sweep::plan.count()){
   streaming=false;sweep::finish("SCAN");
  }else fixedKHz=sweep::plan.center();
 }
 delay(3+seq%11);
}

