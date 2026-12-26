// SPDX-License-Identifier: GPL-3.0-or-later
// RX loop adapted from kaboom748/ESP8266-Zigbee V2. Gain and initialization from ESP-AnalogRadio.
/*
  RX PHY tuning, PBUS gain and IQ estimator setup adapted from SP8ESA.
  https://github.com/SP8ESA/ESP8266_2.4GHz_SSB_TRX

  MIT License

  Copyright (c) 2026 SP8ESA

  Permission is hereby granted, free of charge, to any person obtaining a copy
  of this software and associated documentation files (the "Software"), to deal
  in the Software without restriction, including without limitation the rights
  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
  copies of the Software, and to permit persons to whom the Software is
  furnished to do so, subject to the following conditions:

  The above copyright notice and this permission notice shall be included in all
  copies or substantial portions of the Software.

  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
  SOFTWARE.
*/
#pragma once
#include "Bus.h"
#include <ESP8266WiFi.h>
namespace wb {
static inline __attribute__((always_inline)) unsigned now(){
  unsigned t;asm volatile("rsr.ccount %0":"=a"(t)::"memory");return t;
}
static unsigned IRAM_ATTR sdm(){return ir(99,0,3)*65536u+ir(99,0,4)*256u+ir(99,0,5);}

constexpr uint32_t ctl=0x6000057cu, sumI=0x600005dcu, sumQ=0x600005e0u;
// Raw APB accesses. The loop runs entirely from IRAM.
static inline __attribute__((always_inline)) uint32_t fetch(unsigned addr){
  uint32_t x;
  asm volatile("l32i %0,%1,0":"=a"(x):"a"(addr):"memory");
  return x;
}
static inline __attribute__((always_inline)) void issue(unsigned v){
  asm volatile("s32i %0,%1,0"::"a"(v),"a"(ctl):"memory");
}
constexpr unsigned pbusCmd=PC;
static bool startPhy() {
  WiFi.persistent(false);
  if (!WiFi.mode(WIFI_STA)) return false;
  wifi_station_set_auto_connect(0);
  wifi_station_set_reconnect_policy(false);
  wifi_station_disconnect();
  if (!wifi_set_sleep_type(NONE_SLEEP_T)) return false;
  delay(100);
  return true;
}

static void setReceiveGain(int rf,int vga) {
  using Call=void(*)(void);
  if (rf<0) {
    if (rd(pbusCmd)&1u) reinterpret_cast<Call>(0x40007648u)();
    return;
  }
  using Read=uint32_t(*)(uint32_t,uint32_t);
  using Force=void(*)(uint32_t,uint32_t,uint32_t);
  static const uint8_t rfTable[]={0x00,0x40,0x60,0x70,0x78,0x7c,0x7f};
  reinterpret_cast<Call>(0x4000737cu)();
  const auto read=reinterpret_cast<Read>(0x400074d8u);
  const auto force=reinterpret_cast<Force>(0x4000747cu);
  force(3,1,rfTable[rf]);
  force(3,2,(read(3,2)&0x1c7u)|(static_cast<uint32_t>(vga)<<3));
}

// Packed I/Q leaves enough memory for two complete LTE half-frames.
constexpr int N=16480;
struct IQ { int8_t i,q; };
static IQ samples[N];
static unsigned sampleZero; // scheduled CPU cycle of first I/Q sample
static unsigned IRAM_ATTR __attribute__((noinline,optimize("O2"))) acquire(unsigned cycles){
 unsigned rx=rd(RX),orig=rd(ctl)&~DONE;
 if((orig&2)||ir(101,4,0)!=0xc6||ioBad)return 0;
 wr(RX,rx|(1u<<27));
 iw(101,4,0,0xe6); // ESP8266EX on this bench, 5/6 RX mixer
 unsigned t=now();while(now()-t<480000u){}
 unsigned elapsed=0;
 if(ir(101,4,0)==0xe6&&!ioBad){
  unsigned base=(orig&0x7ffa0001u)|29;
  wr(ctl,base);
  unsigned start=now()+200,due=start;
  for(int j=0;j<N;j++){
   while(int(now()-due)<0){}
   issue(base|2u);
   asm volatile(".rept 26\nnop\n.endr":::"memory");
   unsigned i=fetch(sumI),q=fetch(sumQ);
   issue(base);
   samples[j]={int8_t(i>>9),int8_t(q>>9)};
   due+=cycles;
  }
  elapsed=now()-start;
  sampleZero=start;
  wr(ctl,orig);
 }
 iw(101,4,0,0xc6);wr(RX,rx);
 return elapsed;
}
static void setKHz(int f){
 int mhz=(f+500)/1000;
 int off=(f-mhz*1000)*1024;
 set_rf_freq_offset(chip6_phy_init_ctrl[1],mhz,(off+(off<0?-500:500))/1000);
 delayMicroseconds(150);
}
static bool ready=false;
static void begin(){
 ready=ESP.getCpuFreqMHz()==160 && startPhy() && wifi_set_channel(6);
 delay(50);
 ready=ready && wifi_get_channel()==6 && chip6_phy_init_ctrl[1]==1
       && ir(101,4,0)==0xc6 && !ioBad;
}
// At 100 cycles, an image 1.6 MHz away lands on another 100 kHz channel.
// At 101 cycles the first image lands 15.84 kHz off the channel raster.
// Restore the original 1.6 Msps DSP grid in place, working backwards.
static void resample101(){
 int n=(N-1)*100/101,r=(N-1)*100%101;
 for(int j=N-1;j>0;--j){
  const IQ a=samples[n],b=samples[n+1];
  const int i=a.i*(101-r)+b.i*r,q=a.q*(101-r)+b.q*r;
  // Exact truncation by 101 over the bounded signed 8-bit input range.
  samples[j]={int8_t(((i+(i<0?-50:50))*5191)/524288),int8_t(((q+(q<0?-50:50))*5191)/524288)};
  if(++r==101)r=0;else --n;
 }
}
static unsigned listen(int khz,int gain,unsigned cycles){
 if(!ready||khz<1900000||khz>2200000||gain<0||gain>55)return 0;
 Serial.flush();
 unsigned mac=rd(MAC);wr(MAC,0);
 int pll=(khz*6+2)/5;
 setKHz(pll);
 unsigned w=sdm(),expected=(uint64_t(pll)*262144+39000)/78000-2097152;
 unsigned dt=0;
 if(abs(int(w-expected))<=6 && (ir(98,1,7)&0x98)==0x80 && !ioBad){
  setReceiveGain(gain/8,gain%8);delayMicroseconds(220);
  unsigned ps=xt_rsil(15);dt=acquire(cycles);xt_wsr_ps(ps);
  setReceiveGain(-1,0);
 }
 setKHz(2437000);
 ready=ir(101,4,0)==0xc6&&abs(int(sdm()-6093168u))<7&&(ir(98,1,7)&128)&&!ioBad;
 if(ready)wr(MAC,mac);
 return ready?dt:0;
}
} // wb
