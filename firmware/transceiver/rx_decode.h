/* Bounded, capture-only DBPSK detector. No dispatch, CAN forwarding or RF output.
 * 8 kS/s real ADC, 1200 baud; integer mixing, 16 symbol timing hypotheses.
 * Search 400..2600 Hz in 25 Hz steps. Returns only the first CRC-valid frame.
 * This is a bench acquisition envelope, not full-band frequency acquisition. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "bpsk_packet.h"
static const int16_t rd_sine[256] = {
0,804,1608,2410,3212,4011,4808,5602,6393,7179,7962,8739,9512,10278,11039,11793,12539,13279,14010,14732,15446,16151,16846,17530,18204,18868,19519,20159,20787,21403,22005,22594,23170,23731,24279,24811,25329,25832,26319,26790,27245,27683,28105,28510,28898,29268,29621,29956,30273,30571,30852,31113,31356,31580,31785,31971,32137,32285,32412,32521,32609,32678,32728,32757,32767,32757,32728,32678,32609,32521,32412,32285,32137,31971,31785,31580,31356,31113,30852,30571,30273,29956,29621,29268,28898,28510,28105,27683,27245,26790,26319,25832,25329,24811,24279,23731,23170,22594,22005,21403,20787,20159,19519,18868,18204,17530,16846,16151,15446,14732,14010,13279,12539,11793,11039,10278,9512,8739,7962,7179,6393,5602,4808,4011,3212,2410,1608,804,0,-804,-1608,-2410,-3212,-4011,-4808,-5602,-6393,-7179,-7962,-8739,-9512,-10278,-11039,-11793,-12539,-13279,-14010,-14732,-15446,-16151,-16846,-17530,-18204,-18868,-19519,-20159,-20787,-21403,-22005,-22594,-23170,-23731,-24279,-24811,-25329,-25832,-26319,-26790,-27245,-27683,-28105,-28510,-28898,-29268,-29621,-29956,-30273,-30571,-30852,-31113,-31356,-31580,-31785,-31971,-32137,-32285,-32412,-32521,-32609,-32678,-32728,-32757,-32767,-32757,-32728,-32678,-32609,-32521,-32412,-32285,-32137,-31971,-31785,-31580,-31356,-31113,-30852,-30571,-30273,-29956,-29621,-29268,-28898,-28510,-28105,-27683,-27245,-26790,-26319,-25832,-25329,-24811,-24279,-23731,-23170,-22594,-22005,-21403,-20787,-20159,-19519,-18868,-18204,-17530,-16846,-16151,-15446,-14732,-14010,-13279,-12539,-11793,-11039,-10278,-9512,-8739,-7962,-7179,-6393,-5602,-4808,-4011,-3212,-2410,-1608,-804
};
typedef struct {
 uint8_t packet[240]; unsigned size, frequency; uint32_t sequence;
 unsigned sync_hits, header_rejects, crc_failures, crc_passes;
} rd_result;
typedef struct {
 uint32_t sync; unsigned bits, bytes, wanted; uint8_t body[251];
 int64_t integral_re,integral_im;
 int32_t reference_re,reference_im; bool collecting, prior_negative;
} rd_lane;
static uint16_t rd_u16(const uint8_t *p){return (uint16_t)((p[0]<<8)|p[1]);}
static uint32_t rd_u32(const uint8_t *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static bool rd_bit_impl(rd_lane *s, unsigned bit, rd_result *out,bool native) {
 if(!s->collecting){
  s->sync=(s->sync<<1)|bit;
  if(s->sync==0x1acffc1d){
   if(!native)++out->sync_hits;
   s->collecting=true;s->bits=s->bytes=s->wanted=0;memset(s->body,0,sizeof(s->body));
  }
  return false;
 }
 s->body[s->bytes]=(uint8_t)((s->body[s->bytes]<<1)|bit);
 if(++s->bits<8)return false;
 s->bits=0;++s->bytes;
 if(s->bytes==7){
  unsigned n=rd_u16(s->body+5);
  if(s->body[0]!=3||n<(native?32u:1u)||n>240){
   if(!native)++out->header_rejects;
   s->collecting=false;s->sync=0;return false;
  }
  s->wanted=7+n+4;
 }
 if(!s->wanted||s->bytes<s->wanted)return false;
 s->collecting=false;s->sync=0;
 unsigned n=s->wanted-11;const uint8_t *p=s->body+7;
 if(bp_crc32(s->body,s->wanted-4)!=rd_u32(s->body+s->wanted-4)){
  if(!native)++out->crc_failures;
  return false;
 }
 if(!native)++out->crc_passes;
 /* Envelope validation only; command acceptance is a separate PING-only gate. */
 if(native && (!((rd_u16(p)==0x0901&&p[7]==1)||(rd_u16(p)==0x1900&&p[7]==0))||(rd_u16(p+2)&0xc000)!=0xc000||rd_u16(p+4)!=n-7||
    p[6]!=1||rd_u16(p+28)!=n-32||bp_crc16(p,n-2)!=rd_u16(p+n-2)))return false;
 out->size=n;out->sequence=rd_u32(s->body+1);memcpy(out->packet,p,n);return true;
}
static inline bool rd_bit(rd_lane *s,unsigned bit,rd_result *out){
 return rd_bit_impl(s,bit,out,true);
}
/* Optional callback between frequency candidates keeps control/service bounded. */
typedef bool (*rd_continue)(void);
/* Start near the measured bench IF before expanding the search.
 * CRC-valid reception updates the first candidate for the next capture. */
enum { RD_IF_LINK_HZ=1550, RD_IF_RECENT_HZ=1675, RD_IF_EARLIER_HZ=1325 };
static unsigned rd_preferred_hz;
#if TRANSCEIVER_ENGINEERING_A
/* Visit every tenth offset first, then fill the intervening 25 Hz steps.
 * Keep all 88 offsets on each side, with the same service cadence. */
static unsigned rd_search_offset(unsigned pair){
 enum { stride=10, coarse_count=(2600-400)/(25*stride) };
 if(pair<=coarse_count)return pair*stride;
 pair-=coarse_count;
 return pair+(pair-1)/(stride-1); /* skip the offsets already tested */
}
#endif
static bool rd_decode_impl(const uint16_t *samples,size_t count,rd_result *out,rd_continue proceed,bool native){
 if(!samples||!out||count!=32768)return false;
 uint32_t sum=0;
 for(size_t i=0;i<count;i++){if(!samples[i]||samples[i]>=4095)return false;sum+=samples[i];}
 int32_t mean=(int32_t)(sum/count);
 unsigned preferred=rd_preferred_hz;
 if(!preferred)preferred=native?RD_IF_RECENT_HZ:RD_IF_LINK_HZ;
 const unsigned initial[]={preferred,RD_IF_RECENT_HZ,RD_IF_EARLIER_HZ};
 /* LINK_ACTIVE gets one low-frequency noise rejection pass at its preferred
  * IF. Keep the original pass first and use the same receive deadline. */
 for(int candidate=native?0:-1;candidate<=178;candidate++){
  bool reject_low_frequency=candidate==0 && !native;
  int trial;
  if(candidate<=0){
   trial=(int)preferred;
  }else if(candidate<3){
   trial=(int)initial[candidate];
   if(initial[candidate]==initial[0])continue;
  }else{
   unsigned step=candidate-2;
   int offset=(int)((step+1)/2)*25;
#if TRANSCEIVER_ENGINEERING_A
   if(!native)offset=(int)rd_search_offset((step+1)/2)*25;
#endif
   trial=(int)preferred+(step%2 ? -offset : offset);
   if(trial==RD_IF_RECENT_HZ || trial==RD_IF_EARLIER_HZ)continue;
  }
  if(trial<400||trial>2600)continue;
  unsigned hz=(unsigned)trial;
  if(proceed&&!proceed())return false;
  /* At 8 kS/s, a sample spans 12 ticks and a symbol spans 80.
   * Evaluate 16 evenly spaced symbol phases using one shared integral. */
  enum { lanes_count=16, sample_ticks=12, lane_ticks=5 };
  /* Single decoder owner. Keep lane state off the Pico stack. */
  static rd_lane lanes[lanes_count];
  memset(lanes,0,sizeof(lanes));
  uint32_t phase=0,step=(uint32_t)(((uint64_t)hz<<32)/8000);
  int64_t integral_re=0,integral_im=0;
  unsigned boundary=0,next_tick=0;
  for(size_t i=0;i<count;i++,phase+=step){
   /* Service CAN, ADC DMA and the receive deadline during the search. */
   if(!native && i && !(i&127u) && proceed && !proceed())return false;
   int32_t v=(int32_t)samples[i]-mean;
   if(reject_low_frequency)v=i?(int32_t)samples[i]-samples[i-1]:0;
   /* Keep the mixed samples precise and the symbol dot product in int64_t. */
   int32_t re=v*rd_sine[((phase>>24)+64)&255]/64;
   int32_t im=v*rd_sine[phase>>24]/64;
   unsigned tick=(unsigned)i*sample_ticks;
   for(;next_tick<tick+sample_ticks;next_tick+=lane_ticks,++boundary){
    rd_lane *s=&lanes[boundary%lanes_count];
    int weight=(int)(next_tick-tick);
    int64_t end_re=integral_re+re*weight,end_im=integral_im+im*weight;
    /* Each lane integrates between consecutive boundaries of its own phase. */
    int32_t symbol_re=(int32_t)(end_re-s->integral_re);
    int32_t symbol_im=(int32_t)(end_im-s->integral_im);
    s->integral_re=end_re;s->integral_im=end_im;
    /* Fold each symbol toward its running phase reference before averaging.
     * Differential bits are sign changes and do not depend on reference polarity. */
    bool negative=(int64_t)symbol_re*s->reference_re+(int64_t)symbol_im*s->reference_im<0;
    if(boundary>=2*lanes_count &&
       rd_bit_impl(s,negative!=s->prior_negative,out,native)){
     out->frequency=hz;rd_preferred_hz=hz;return true;
    }
    if(negative){symbol_re=-symbol_re;symbol_im=-symbol_im;}
    s->reference_re+=(symbol_re-s->reference_re)/2;
    s->reference_im+=(symbol_im-s->reference_im)/2;
    s->prior_negative=negative;
   }
   integral_re+=re*sample_ticks;integral_im+=im*sample_ticks;
  }
 }
 return false;
}
static inline bool rd_decode(const uint16_t *samples,size_t count,rd_result *out,rd_continue proceed){
 return rd_decode_impl(samples,count,out,proceed,true);
}
