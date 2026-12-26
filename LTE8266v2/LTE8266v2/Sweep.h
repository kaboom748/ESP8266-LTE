// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A bounded, self-contained sweep. No per-channel memory, no host pacing.
namespace sweep {
struct Plan {
 int low,high,step,gain,hz,reps,done;
 bool valid() const {
  return low>=1900000&&low<=high&&high<=2200000&&step>=100&&step<=10000
   &&!(low%100||high%100||step%100)&&gain>=0&&gain<=55&&hz>=-60000&&hz<=60000
   &&reps>=1&&reps<=8;
 }
 int count() const {return ((high-low)/step+1)*reps;}
 int center() const {return low+step*(done/reps);}
 void describe(bool active) const {
  Serial.printf("%s %d %d %d %d %d %d",active?"ACTIVE":"BEGIN",low,high,step,gain,hz,reps);
  if(active)Serial.printf(" %d",done);
  Serial.println();
 }
};
static Plan plan={};
static bool active=false;
// Parse exactly n signed decimal fields. Reject overflow and trailing junk.
static bool numbers(const char *p,int *v,int n){
 for(int k=0;k<n;k++){
  if(*p!=' '&&*p!='\t')return false;
  while(*p==' '||*p=='\t')p++;
  bool neg=*p=='-';
  if(neg||*p=='+')p++;
  if(*p<'0'||*p>'9')return false;
  int x=0;
  while(*p>='0'&&*p<='9'){
   x=10*x+(*p++-'0');
   if(x>2200000)return false;
  }
  v[k]=neg?-x:x;
 }
 return !*p;
}
static void finish(const char* reason){
 if(active){active=false;Serial.printf("END %s\n",reason);}
}
}
