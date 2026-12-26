// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Receiver-side timekeeping for Crystal. No flash, Wi-Fi time service, PLL
// adjustments or persistent PC settings. Capture is always at 160 MHz.
namespace crystal {
struct Stamp { uint32_t rtc,cpu,frc,sys; };
struct Probe { int id; Stamp at; };
static Probe ref[6];
static uint32_t cal;  // nominal us per RTC tick, fixed-point Q12, held over run
static Stamp point, previous;
static uint64_t epoch, rtcTicks, cpuTicks;
static bool started;
static int trim;
static uint32_t crc32(const uint8_t *p,size_t n){
 uint32_t v=~0u;
 while(n--){
  v^=*p++;
  for(int b=0;b<8;b++)v=(v>>1)^((v&1)?0xedb88320u:0);
 }
 return ~v;
}
static void report(const char *msg){
 Serial.printf("%s %08X\n",msg,crc32((const uint8_t*)msg,strlen(msg)));
}
static void clear(){
 epoch=0;cal=0;started=false;trim=0;
 for(auto &p:ref)p.id=0;
}
static void begin(){
 if(started)return;
 uint32_t v[5];
 for(unsigned i=0;i<5;i++){
  v[i]=system_rtc_clock_cali_proc();
  for(unsigned j=i;j>0&&v[j]<v[j-1];j--){uint32_t z=v[j-1];v[j-1]=v[j];v[j]=z;}
  delay(1);
 }
 // Refuse to invent a nominal RTC frequency if its calibration failed.
 cal=(v[2]>=8192&&v[2]<=81920)?v[2]:0;
 started=true;
}
static Stamp readStamp(){
 Stamp s;
 // Anchor all readings between two CPU counter reads; retry after preemption.
 for(int j=0;j<4;j++){
  const unsigned a=wb::now();
  s.sys=system_get_time();
  s.rtc=wb::rd(0x6000071cu);
  s.frc=wb::rd(0x60000624u);
  const unsigned dt=wb::now()-a;
  if(dt<480){s.cpu=a+dt/2;return s;}
 }
 return {};  // invalid stamp, rejected by host via impossible lead
}
static void capture(int correction){
 begin();
 point=readStamp();trim=correction;
 if(!point.cpu&&!point.sys&&!point.rtc&&!point.frc){epoch=0;return;}
 if(epoch){
  const uint32_t us=point.sys-previous.sys;
  const uint32_t cycles=point.cpu-previous.cpu;
  // Stay below the shortest CCOUNT wrap in this mode. No extrapolation
  // through resets, long stalls or changes of processor speed.
  if(us>20000000u || (cycles/160u>us+1000u)||(us>cycles/160u+1000u))epoch=0;
  else {rtcTicks+=uint32_t(point.rtc-previous.rtc);cpuTicks+=cycles;}
  previous=point;
 }
}
static void header(int id,uint32_t word){
 const uint64_t rtcDelta=(rtcTicks*cal+2048)>>12;
 const uint64_t rtc=epoch?epoch+rtcDelta:0,cpu=epoch?epoch+(cpuTicks+80)/160:0;
 // Mean rate since sync, in hundredths of a ppm relative to fixed Q12.
 // This is a separate logical clock. Neither raw counter is modified.
 const uint64_t corrected=epoch?epoch+uint64_t(double(rtcDelta)*1e8/(1e8+trim)+0.5):0;
 const uint32_t lead=point.cpu||point.sys||point.rtc||point.frc?wb::sampleZero-point.cpu:0;
 char msg[226];
 snprintf(msg,sizeof msg,"CLOCK %d %u %u %u %u %u %u %llu %llu %llu %d %08X",id,
  point.rtc,point.cpu,point.frc,point.sys,lead,cal,
  (unsigned long long)rtc,(unsigned long long)cpu,(unsigned long long)corrected,trim,word);
 report(msg);
}
static void probe(int id){
 begin();
 Probe &p=ref[id%6];p.at=readStamp();p.id=id;
 char msg[108];
 snprintf(msg,sizeof msg,"REF %d %u %u %u %u %u",id,p.at.rtc,p.at.cpu,p.at.frc,p.at.sys,cal);
 report(msg);
}
static void setTime(const int *a){
 const Probe &p=ref[a[0]%6];
 if(!started||!cal||p.id!=a[0]||(!p.at.rtc&&!p.at.cpu&&!p.at.sys&&!p.at.frc)||
    system_get_time()-p.at.sys>5000000u||a[1]<1||a[1]>100000||a[2]<0||
    a[2]>=86400||a[3]<0||a[3]>=1000000){Serial.println("ERR TUTC");return;}
 epoch=(uint64_t(a[1])*86400+a[2])*1000000+a[3];
 previous=p.at;rtcTicks=cpuTicks=0;
 char msg[60];
 snprintf(msg,sizeof msg,"UTC %d %llu",a[0],(unsigned long long)epoch);
 report(msg);
}
}
