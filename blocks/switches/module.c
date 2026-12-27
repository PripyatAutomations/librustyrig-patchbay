// SPDX-License-Identifier: GPL-2.0-only
/* 1->8 output switch and 8->1 input switch. Graph wires and the physical
 * per-output publications are owned by the client/server, not this DSO. */
#include <rrpb/abi.h>
#include <rrpb/pcm.multiport.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifndef RRPB_GENERATION
#error "RRPB_GENERATION required"
#endif
#ifndef RRPB_SOURCE_REVISION
#define RRPB_SOURCE_REVISION "unknown"
#endif
typedef struct {
   unsigned kind, rate; /* 1/2 = 8-way; 3 = A/B In; 4 = A/B Out */
   bool select_b;
   float blend;
} switch_instance;
static const rr_block_plugin_port_v1_t out_ports[]={
   {"input.pcm",RR_BLOCK_PLUGIN_PCM_F32,false,1},
   {"control.select",RR_BLOCK_PLUGIN_NUMBER,false,1},
   {"output.1",RR_BLOCK_PLUGIN_PCM_F32,true,1},
   {"output.2",RR_BLOCK_PLUGIN_PCM_F32,true,1},
   {"output.3",RR_BLOCK_PLUGIN_PCM_F32,true,1},
   {"output.4",RR_BLOCK_PLUGIN_PCM_F32,true,1},
   {"output.5",RR_BLOCK_PLUGIN_PCM_F32,true,1},
   {"output.6",RR_BLOCK_PLUGIN_PCM_F32,true,1},
   {"output.7",RR_BLOCK_PLUGIN_PCM_F32,true,1},
   {"output.8",RR_BLOCK_PLUGIN_PCM_F32,true,1}
};
static const rr_block_plugin_port_v1_t in_ports[]={
   {"input.1",RR_BLOCK_PLUGIN_PCM_F32,false,1},
   {"input.2",RR_BLOCK_PLUGIN_PCM_F32,false,1},
   {"input.3",RR_BLOCK_PLUGIN_PCM_F32,false,1},
   {"input.4",RR_BLOCK_PLUGIN_PCM_F32,false,1},
   {"input.5",RR_BLOCK_PLUGIN_PCM_F32,false,1},
   {"input.6",RR_BLOCK_PLUGIN_PCM_F32,false,1},
   {"input.7",RR_BLOCK_PLUGIN_PCM_F32,false,1},
   {"input.8",RR_BLOCK_PLUGIN_PCM_F32,false,1},
   {"control.select",RR_BLOCK_PLUGIN_NUMBER,false,1},
   {"output.pcm",RR_BLOCK_PLUGIN_PCM_F32,true,1}
};
static const rr_block_plugin_port_v1_t ab_in_ports[]={
   {"input.a",RR_BLOCK_PLUGIN_PCM_F32,false,1},
   {"input.b",RR_BLOCK_PLUGIN_PCM_F32,false,1},
   {"control.select",RR_BLOCK_PLUGIN_NUMBER,false,1},
   {"output.pcm",RR_BLOCK_PLUGIN_PCM_F32,true,1}
};
static const rr_block_plugin_port_v1_t ab_out_ports[]={
   {"input.pcm",RR_BLOCK_PLUGIN_PCM_F32,false,1},
   {"control.select",RR_BLOCK_PLUGIN_NUMBER,false,1},
   {"output.a",RR_BLOCK_PLUGIN_PCM_F32,true,1},
   {"output.b",RR_BLOCK_PLUGIN_PCM_F32,true,1}
};
static const rrpb_pcm_multiport_class_v1_t classes[]={
   {"rr-core:audio/output-switch-1x8",out_ports,10,1,8,16000,48000},
   {"rr-core:audio/input-switch-8x1",in_ports,10,8,1,16000,48000},
   {"rr-core:audio/a-b-in",ab_in_ports,4,2,1,16000,48000},
   {"rr-core:audio/a-b-out",ab_out_ports,4,1,2,16000,48000}
};
static const rrpb_block_descriptor blocks[]={
   {"rr-core:audio/output-switch-1x8","Output Switch (1 -> 8)","Routing",1},
   {"rr-core:audio/input-switch-8x1","Input Switch (8 -> 1)","Routing",1},
   {"rr-core:audio/a-b-in","A/B In","Routing",1},
   {"rr-core:audio/a-b-out","A/B Out","Routing",1}
};
static void *sw_create(const char *type,const rr_block_plugin_instance_v1_t *cfg) {
   if(!type || !cfg || !cfg->instance_id || !*cfg->instance_id ||
      cfg->channels!=1 ||
      (cfg->rate!=16000 && cfg->rate!=44100 && cfg->rate!=48000))
      return NULL;
   unsigned kind=0;
   if(!strcmp(type,classes[0].type_id))kind=1;
   else if(!strcmp(type,classes[1].type_id))kind=2;
   else if(!strcmp(type,classes[2].type_id))kind=3;
   else if(!strcmp(type,classes[3].type_id))kind=4;
   else return NULL;
   switch_instance *sw=calloc(1,sizeof(*sw));
   if(!sw)return NULL;
   sw->kind=kind;
   sw->rate=cfg->rate;
   return sw;
}
static bool sw_process(void *instance,
                       const float *const *inputs,uint32_t ninputs,
                       float *const *outputs,uint32_t noutputs,
                       size_t frames,unsigned selected,uint32_t *active) {
   switch_instance *sw=instance;
   if(!sw || !inputs || !outputs || !active || !frames ||
      frames>RR_BLOCK_PLUGIN_MAX_PROCESS_FRAMES)
      return false;
   /* A/B classes encode normalized CV as 0..1000 in the existing
    * selected field. Zero means A, not Off. All routing and fanout is
    * still host-owned; this runtime owns hysteresis and crossfade state. */
   if(sw->kind>=3) {
      const unsigned ni=sw->kind==3?2u:1u;
      const unsigned no=sw->kind==3?1u:2u;
      if(ninputs!=ni || noutputs!=no || selected>1000u)return false;
      *active=0;
      for(unsigned i=0;i<no;i++)
         if(outputs[i])memset(outputs[i],0,frames*sizeof(float));
      if(selected>=600u)sw->select_b=true;
      else if(selected<=400u)sw->select_b=false;
      const float change=fminf(1.f,200.f/(float)sw->rate);
      if(sw->kind==3 && !outputs[0])return false;
      if(sw->kind==4 && (!outputs[0] || !outputs[1]))return false;
      for(size_t i=0;i<frames;i++) {
         const float target=sw->select_b?1.f:0.f;
         const float delta=target-sw->blend;
         sw->blend+=fmaxf(-change,fminf(change,delta));
         if(sw->kind==3) {
            const float a=inputs[0] && isfinite(inputs[0][i]) ? inputs[0][i]:0.f;
            const float b=inputs[1] && isfinite(inputs[1][i]) ? inputs[1][i]:0.f;
            outputs[0][i]=a*(1.f-sw->blend)+b*sw->blend;
         } else {
            const float v=inputs[0] && isfinite(inputs[0][i]) ? inputs[0][i]:0.f;
            outputs[0][i]=v*(1.f-sw->blend);
            outputs[1][i]=v*sw->blend;
         }
      }
      *active=sw->kind==3 ? 1u : 3u;
      return true;
   }
   if(selected>8 ||
      ninputs!=(sw->kind==1 ? 1u:8u) ||
      noutputs!=(sw->kind==1 ? 8u:1u))return false;
   *active=0;
   /* The host may omit buffers for inactive outlets, avoiding eight
    * redundant scratch buffers in the real-time callback. Provided buffers
    * are cleared, but a consumer is live ONLY when its mask bit is set. */
   for(uint32_t k=0;k<noutputs;k++)
      if(outputs[k])memset(outputs[k],0,frames*sizeof(float));
   if(!selected)return true;
   const unsigned input=sw->kind==1 ? 0u : selected-1u;
   const unsigned output=sw->kind==1 ? selected-1u : 0u;
   if(!inputs[input])return true;
   if(!outputs[output])return false;
   memcpy(outputs[output],inputs[input],frames*sizeof(float));
   *active=UINT32_C(1)<<output;
   return true;
}
static bool sw_save(const void *instance,rr_block_plugin_state_v1_t *state) {
   if(!instance || !state || !state->bytes ||
      state->capacity<sizeof(switch_instance))return false;
   memcpy(state->bytes,instance,sizeof(switch_instance));
   state->format_version=2;
   state->length=sizeof(switch_instance);
   return true;
}
static bool sw_restore(void *instance,const rr_block_plugin_state_v1_t *state) {
   if(!instance || !state || !state->bytes)return false;
   switch_instance *sw=instance;
   if(state->format_version==1 && state->length==2*sizeof(unsigned)) {
      /* Older 8-way switch snapshots had no blend or selector state. */
      const unsigned *old=(const unsigned *)state->bytes;
      return sw->kind<=2 && sw->kind==old[0] && sw->rate==old[1];
   }
   if(state->format_version!=2 || state->length!=sizeof(*sw))return false;
   const switch_instance *old=(const void *)state->bytes;
   if(sw->kind!=old->kind || sw->rate!=old->rate ||
      !isfinite(old->blend) || old->blend<0.f || old->blend>1.f)
      return false;
   sw->select_b=old->select_b;
   sw->blend=old->blend;
   return true;
}
static const rrpb_pcm_multiport_api_v1_t api={
   .abi_version=RRPB_PCM_MULTIPORT_ABI_VERSION,
   .struct_size=sizeof(rrpb_pcm_multiport_api_v1_t),
   .provider_id="rrpb:switches",.provider_version="0.1.0",
   .classes=classes,.class_count=4,
   .create=sw_create,.process=sw_process,
   .save_state=sw_save,.load_state=sw_restore,.destroy=free
};
RRPB_EXPORT const rrpb_pcm_multiport_api_v1_t *
rrpb_pcm_multiport_entry_v1(uint32_t version) {
   return version==RRPB_PCM_MULTIPORT_ABI_VERSION ? &api : NULL;
}
static const rrpb_module_descriptor descriptor={
   .size=sizeof(rrpb_module_descriptor),
   .abi_version=RRPB_MODULE_ABI_VERSION,
   .abi_fingerprint=RRPB_MODULE_ABI_FINGERPRINT,
   .module_id="rrpb.switches",
   .generation=RRPB_GENERATION,
   .source_revision=RRPB_SOURCE_REVISION,
   .blocks=blocks,.block_count=4
};
RRPB_EXPORT const rrpb_module_descriptor *rrpb_module_query(void) {
   return &descriptor;
}
