// SPDX-License-Identifier: GPL-2.0-only
/* Native narrow-tone detector: DSP state belongs to this loadable module.
 * Graph topology, control-source validity and COS publication stay host-owned. */
#include <rrpb/abi.h>
#include <rrpb/block.runtime.h>
#include <rrpb/audio.processors.h>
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
   unsigned rate;
   rr_audio_tone_detector_t tone;
} detector_instance;

static const rr_block_plugin_port_v1_t ports[]={
   {"input.pcm",RR_BLOCK_PLUGIN_PCM_F32,false,1},
   {"output.pcm",RR_BLOCK_PLUGIN_PCM_F32,true,1},
   {"control.frequency_hz",RR_BLOCK_PLUGIN_NUMBER,false,1},
   {"control.tolerance_hz",RR_BLOCK_PLUGIN_NUMBER,false,1},
   {"control.minimum_dbfs",RR_BLOCK_PLUGIN_NUMBER,false,1},
   {"control.minimum_purity",RR_BLOCK_PLUGIN_NUMBER,false,1},
   {"output.detect",RR_BLOCK_PLUGIN_BOOLEAN,true,1}
};
static const rr_block_plugin_class_v1_t classes[]={
   {"rr-core:dsp/tone-detector","Tone Detector",ports,7,16000,48000}
};
static const rrpb_block_descriptor catalog[]={
   {"rr-core:dsp/tone-detector","Tone Detector","DSP",1}
};
static void *create(const char *type,const rr_block_plugin_instance_v1_t *cfg) {
   if(!type || strcmp(type,classes[0].type_id) || !cfg ||
      !cfg->instance_id || !*cfg->instance_id || cfg->channels!=1 ||
      (cfg->rate!=16000 && cfg->rate!=44100 && cfg->rate!=48000))
      return NULL;
   detector_instance *d=calloc(1,sizeof(*d));
   if(!d)return NULL;
   d->rate=cfg->rate;
   if(!rr_audio_tone_detector_set(&d->tone,d->rate,2600.f,50.f,-40.f,.65f)) {
      free(d);
      return NULL;
   }
   return d;
}
static bool process(void *instance,const float *in,float *out,
                    size_t frames,float control) {
   (void)control;
   detector_instance *d=instance;
   if(!d || !in || !out || !frames ||
      frames>RR_BLOCK_PLUGIN_MAX_PROCESS_FRAMES)return false;
   /* Detector returns detection, not execution success. The output always
    * carries valid pass-through PCM even when no tone is present. */
   (void)rr_audio_tone_detector_process(&d->tone,in,frames);
   memcpy(out,in,frames*sizeof(*out));
   return true;
}
static bool set_number(void *instance,const char *property,double value) {
   detector_instance *d=instance;
   if(!d || !property || !isfinite(value))return false;
   if(!strcmp(property,"reset")) {
      if(value!=0.)rr_audio_tone_detector_reset(&d->tone);
      return true;
   }
   float hz=d->tone.center_hz, tolerance=d->tone.tolerance_hz;
   float db=d->tone.minimum_dbfs, purity=d->tone.minimum_purity;
   if(!strcmp(property,"frequency_hz"))hz=(float)value;
   else if(!strcmp(property,"tolerance_hz"))tolerance=(float)value;
   else if(!strcmp(property,"minimum_dbfs"))db=(float)value;
   else if(!strcmp(property,"minimum_purity"))purity=(float)value;
   else return false;
   if(!rr_audio_tone_detector_config_valid(d->rate,hz,tolerance,db,purity))
      return false;
   if(hz==d->tone.center_hz && tolerance==d->tone.tolerance_hz &&
      purity==d->tone.minimum_purity) {
      /* A level-only adjustment retains accumulated spectral history. */
      d->tone.minimum_dbfs=db;
      return true;
   }
   return rr_audio_tone_detector_set(&d->tone,d->rate,hz,tolerance,db,purity);
}
static bool get_number(const void *instance,const char *property,double *value) {
   const detector_instance *d=instance;
   if(!d || !property || !value)return false;
   const rr_audio_tone_detector_t *t=&d->tone;
   if(!strcmp(property,"frequency_hz"))*value=t->center_hz;
   else if(!strcmp(property,"tolerance_hz"))*value=t->tolerance_hz;
   else if(!strcmp(property,"minimum_dbfs"))*value=t->minimum_dbfs;
   else if(!strcmp(property,"minimum_purity"))*value=t->minimum_purity;
   else if(!strcmp(property,"valid"))*value=t->valid;
   else if(!strcmp(property,"detected"))*value=t->detected;
   else if(!strcmp(property,"detected_hz"))*value=t->detected_hz;
   else if(!strcmp(property,"level_dbfs"))*value=t->level_dbfs;
   else if(!strcmp(property,"purity"))*value=t->purity;
   else if(!strcmp(property,"samples_until_analysis")) {
      /* Let the host timestamp COS/KEY edges at the exact next window
       * boundary without leaking provider-owned DSP state or layout. */
      const unsigned remaining=t->filled<t->window ?
         t->window-t->filled :
         t->since_analysis<t->hop ? t->hop-t->since_analysis : 1u;
      *value=remaining ? (double)remaining : 1.;
   }
   else return false;
   return true;
}
static bool save_state(const void *instance,rr_block_plugin_state_v1_t *state) {
   if(!instance || !state || !state->bytes ||
      state->capacity<sizeof(detector_instance))return false;
   memcpy(state->bytes,instance,sizeof(detector_instance));
   state->format_version=1;
   state->length=sizeof(detector_instance);
   return true;
}
static bool load_state(void *instance,const rr_block_plugin_state_v1_t *state) {
   detector_instance *d=instance;
   if(!d || !state || !state->bytes || state->format_version!=1 ||
      state->length!=sizeof(detector_instance))return false;
   const detector_instance *old=(const void *)state->bytes;
   if(old->rate!=d->rate || old->tone.rate!=d->rate)return false;
   memcpy(d,old,sizeof(*d));
   return true;
}
static const rr_block_plugin_api_v1_t api={
   .abi_version=RR_BLOCK_PLUGIN_ABI_VERSION,
   .struct_size=sizeof(rr_block_plugin_api_v1_t),
   .provider_id="rrpb:detectors",
   .provider_version="0.1.0",
   .classes=classes,.class_count=1,
   .create=create,.process=process,.set_number=set_number,
   .get_number=get_number,.save_state=save_state,
   .load_state=load_state,.destroy=free
};
RRPB_EXPORT const rr_block_plugin_api_v1_t *
rr_block_plugin_entry_v1(uint32_t version) {
   return version==RR_BLOCK_PLUGIN_ABI_VERSION?&api:NULL;
}
static const rrpb_module_descriptor descriptor={
   .size=sizeof(rrpb_module_descriptor),
   .abi_version=RRPB_MODULE_ABI_VERSION,
   .abi_fingerprint=RRPB_MODULE_ABI_FINGERPRINT,
   .module_id="rrpb.detectors",
   .generation=RRPB_GENERATION,
   .source_revision=RRPB_SOURCE_REVISION,
   .blocks=catalog,.block_count=1
};
RRPB_EXPORT const rrpb_module_descriptor *rrpb_module_query(void) {
   return &descriptor;
}
