// SPDX-License-Identifier: GPL-2.0-only
/* Initial native provider for the four inline utility DSP families.
 * This file is a candidate module, NOT yet installed into a running graph.
 * Graph ownership and quiescent hot replacement belong to the host. */
#include <rrpb/block.runtime.h>
#include <rrpb/abi.h>
#include <rrpb/audio.processors.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
/* 0 = legacy combined test, 1 = audio family, 2 = DSP family. */
#ifndef RRPB_UTILITY_FAMILY
#define RRPB_UTILITY_FAMILY 0
#endif
#if RRPB_UTILITY_FAMILY < 0 || RRPB_UTILITY_FAMILY > 2
#error "Invalid RRPB_UTILITY_FAMILY"
#endif

#if defined(_WIN32)
#define RR_PLUGIN_EXPORT __declspec(dllexport)
#else
#define RR_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif
typedef struct {
   char kind; /* F Beep Buster, V speech, S squelch, C comfort noise */
   uint32_t rate;
   float threshold, level_db, reduction_db, sensitivity, score;
   bool bypass, adaptive, comfort;
   float offset_db;
   rr_audio_inline_gate_t gate;
   rr_speech_detector_t vad;
   rr_audio_autonotch_t notch;
   rr_audio_limiter_t limiter; /* Generation-3 state tail. */
} rr_utility_plugin_t;

/* Prior installed generations serialized the native DSP structs directly
 * as format 1. Retain that exact old layout for non-destructive hot reload;
 * adding adaptive/comfort policy fields must not strand live sessions. */
typedef struct {
   char kind;
   uint32_t rate;
   float threshold, level_db, reduction_db, sensitivity, score;
   bool bypass;
   rr_audio_inline_gate_t gate;
   rr_speech_detector_t vad;
   rr_audio_autonotch_t notch;
} rr_utility_plugin_state_v1_t;
typedef struct {
   char kind;
   uint32_t rate;
   float threshold, level_db, reduction_db, sensitivity, score;
   bool bypass, adaptive, comfort;
   float offset_db;
   rr_audio_inline_gate_t gate;
   rr_speech_detector_t vad;
   rr_audio_autonotch_t notch;
} rr_utility_plugin_state_v2_t;

#if RRPB_UTILITY_FAMILY != 2
static const rr_block_plugin_port_v1_t gate_ports[]={
   {"input.pcm",RR_BLOCK_PLUGIN_PCM_F32,false,1},
   {"output.pcm",RR_BLOCK_PLUGIN_PCM_F32,true,1},
   {"control.level",RR_BLOCK_PLUGIN_NUMBER,false,1}
};
#endif
#if RRPB_UTILITY_FAMILY != 1
static const rr_block_plugin_port_v1_t speech_ports[]={
   {"input.pcm",RR_BLOCK_PLUGIN_PCM_F32,false,1},
   {"output.pcm",RR_BLOCK_PLUGIN_PCM_F32,true,1},
   {"output.score",RR_BLOCK_PLUGIN_NUMBER,true,1},
   {"output.cos",RR_BLOCK_PLUGIN_BOOLEAN,true,1}
};
static const rr_block_plugin_port_v1_t notch_ports[]={
   {"input.pcm",RR_BLOCK_PLUGIN_PCM_F32,false,1},
   {"output.pcm",RR_BLOCK_PLUGIN_PCM_F32,true,1},
   {"control.reduction_db",RR_BLOCK_PLUGIN_NUMBER,false,1},
   {"control.sensitivity",RR_BLOCK_PLUGIN_NUMBER,false,1},
   {"output.detect",RR_BLOCK_PLUGIN_BOOLEAN,true,1}
};
#endif
static const rr_block_plugin_class_v1_t classes[]={
#if RRPB_UTILITY_FAMILY != 1
   {"rr-core:dsp/beep-buster","Beep Buster",notch_ports,5,16000,16000},
   {"rr-core:dsp/speech-detector","Speech Detector",speech_ports,4,16000,48000},
#endif
#if RRPB_UTILITY_FAMILY != 2
   {"rr-core:audio/squelch","Squelch",gate_ports,3,16000,48000},
   {"rr-core:audio/cng","Comfort Noise Generator",gate_ports,3,16000,48000},
   {"rr-core:audio/noise-gate","Noise Gate",gate_ports,3,16000,48000},
   {"rr-core:audio/limiter","Limiter / Clipper",gate_ports,3,16000,48000}
#endif
};

static void *utility_create(const char *type, const rr_block_plugin_instance_v1_t *cfg) {
   if(!type || !cfg || !cfg->instance_id || !*cfg->instance_id ||
      cfg->channels!=1 ||
      (cfg->rate!=16000 && cfg->rate!=44100 && cfg->rate!=48000))
      return NULL;
   char kind=0;
#if RRPB_UTILITY_FAMILY != 1
   if(!strcmp(type,"rr-core:dsp/beep-buster") && cfg->rate==16000)kind='F';
   else if(!strcmp(type,"rr-core:dsp/speech-detector"))kind='V';
#endif
#if RRPB_UTILITY_FAMILY != 2
   if(!strcmp(type,"rr-core:audio/squelch"))kind='S';
   else if(!strcmp(type,"rr-core:audio/cng"))kind='C';
   else if(!strcmp(type,"rr-core:audio/noise-gate"))kind='G';
   else if(!strcmp(type,"rr-core:audio/limiter"))kind='L';
#endif
   if(!kind)return NULL;
   rr_utility_plugin_t *u=calloc(1,sizeof(*u));
   if(!u)return NULL;
   u->kind=kind;
   u->rate=cfg->rate;
   u->threshold=kind=='S'?.6f:.5f;
   u->level_db=-48.f;
   u->reduction_db=30.f;
   u->sensitivity=5.f;
   u->adaptive=kind!='C';
   u->comfort=kind=='C';
   u->offset_db=15.f;
   /* Each independently placed CNG/gate instance gets its own stable
    * random sequence. The old global seed correlated two parallel blocks. */
   uint32_t seed=UINT32_C(2166136261);
   for(const unsigned char *p=(const unsigned char *)cfg->instance_id;
       *p;p++)seed=(seed^*p)*UINT32_C(16777619);
   rr_audio_inline_gate_init(&u->gate,cfg->rate,1,seed);
   rr_speech_detector_init(&u->vad,cfg->rate);
   rr_audio_autonotch_init(&u->notch);
   rr_audio_limiter_init(&u->limiter,cfg->rate,1);
   if(kind=='L')rr_audio_limiter_set(&u->limiter,RR_AUDIO_LIMITER,-6.f,80.f);
   if(kind=='S')rr_audio_squelch_set(&u->gate.gate,.6f,.4f);
   if(kind=='G') {
      u->threshold=-36.f;
      rr_audio_gate_set(&u->gate.gate,-36.f,-42.f,5.f,120.f,150.f);
   }
   if(kind=='C') {
      u->gate.comfort_enabled=true;
      rr_audio_inline_gate_set_adaptive(&u->gate,false,15.f);
      rr_comfort_noise_set(&u->gate.noise,-48.f,80.f);
   }
   return u;
}
static bool utility_process(void *instance,const float *in,float *out,
                            size_t count,float control) {
   rr_utility_plugin_t *u=instance;
   if(!u || !in || !out || !count || count>RR_BLOCK_PLUGIN_MAX_PROCESS_FRAMES)
      return false;
   switch(u->kind) {
   case 'F':
      if(u->bypass || u->reduction_db<=0.f) {
         /* True bypass must discard stale detector/IIR history. */
         memset(u->notch.tracks,0,sizeof(u->notch.tracks));
         u->notch.window_count=0;
         u->notch.active_count=u->notch.hold_frames=0;
         u->notch.frequency_hz=u->notch.candidate_hz=
            u->notch.steady_hz=u->notch.blend=0.f;
         memcpy(out,in,count*sizeof(*out));
      } else {
         u->notch.sensitivity=u->sensitivity;
         rr_audio_autonotch_process(&u->notch,in,out,count,u->reduction_db);
      }
      return true;
   case 'V':
      u->score=rr_speech_detector_process(&u->vad,in,count);
      memcpy(out,in,count*sizeof(*out));
      return true;
   case 'G':
   case 'S':
      rr_audio_inline_gate_process(&u->gate,in,out,count,control);
      return true;
   case 'L':
      rr_audio_limiter_process(&u->limiter,in,out,count);
      return true;
   case 'C':
      rr_comfort_noise_set(&u->gate.noise,u->level_db,80.f);
      rr_audio_inline_gate_process(&u->gate,in,out,count,-1.f);
      return true;
   default:return false;
   }
}
static bool utility_set(void *instance,const char *name,double value) {
   rr_utility_plugin_t *u=instance;
   if(!u || !name || !isfinite(value))return false;
   if(!strcmp(name,"reduction_db") && u->kind=='F' && value>=0. && value<=120.)
      u->reduction_db=(float)value;
   else if(!strcmp(name,"sensitivity") && u->kind=='F' && value>=0. && value<=10.)
      u->sensitivity=(float)value;
   else if(!strcmp(name,"bypass") && u->kind=='F' && (value==0. || value==1.))
      u->bypass=value!=0.;
   else if(u->kind=='F' && !strcmp(name,"cw_enabled") &&
           (value==0. || value==1.))
      u->notch.cw_enabled=value!=0.;
   else if(u->kind=='F' && !strcmp(name,"carrier_enabled") &&
           (value==0. || value==1.))
      u->notch.carrier_enabled=value!=0.;
   else if(u->kind=='F' && !strcmp(name,"cw_tail_ms") &&
           value>=100. && value<=30000.)
      u->notch.cw_tail_ms=u->notch.hold_ms=(float)value;
   else if(u->kind=='F' && !strcmp(name,"carrier_tail_ms") &&
           value>=1000. && value<=120000.)
      u->notch.carrier_tail_ms=(float)value;
   else if(u->kind=='F' && !strcmp(name,"cw_detect_ms") &&
           value>=40. && value<=2000.)
      u->notch.cw_detect_ms=(float)value;
   else if(u->kind=='F' && !strcmp(name,"carrier_detect_ms") &&
           value>=100. && value<=10000.)
      u->notch.carrier_detect_ms=(float)value;
   else if(u->kind=='F' && !strcmp(name,"max_cw") &&
           value>=0. && value<=4. && floor(value)==value)
      u->notch.max_cw=(unsigned)value;
   else if(u->kind=='F' && !strcmp(name,"max_carriers") &&
           value>=0. && value<=2. && floor(value)==value)
      u->notch.max_carriers=(unsigned)value;
   else if(!strcmp(name,"threshold") && u->kind=='V' && value>=0. && value<=1.)
      u->threshold=(float)value;
   else if(!strcmp(name,"level_db") && u->kind=='C' && value>=-100. && value<=-18.)
      u->level_db=(float)value;
   else if(!strcmp(name,"limiter_mode") && u->kind=='L' &&
           value>=0. && value<=2. && floor(value)==value)
      rr_audio_limiter_set(&u->limiter,(rr_audio_limit_mode_t)(unsigned)value,
                           u->limiter.ceiling_db,u->limiter.release_ms);
   else if(!strcmp(name,"ceiling_db") && u->kind=='L' &&
           value>=-40. && value<=0.)
      rr_audio_limiter_set(&u->limiter,u->limiter.mode,(float)value,
                           u->limiter.release_ms);
   else if(!strcmp(name,"gate_threshold_db") && u->kind=='G' &&
           value>=-80. && value<=0.) {
      u->threshold=(float)value;
      rr_audio_gate_set(&u->gate.gate,u->threshold,u->threshold-6.f,
                        5.f,120.f,150.f);
   }
   else if(!strcmp(name,"squelch_threshold") && u->kind=='S' &&
           value>=.05 && value<=1.) {
      u->threshold=(float)value;
      rr_audio_squelch_set(&u->gate.gate,u->threshold,
                           fmaxf(.00001f,u->threshold-.2f));
   } else if(!strcmp(name,"adaptive") && (u->kind=='G'||u->kind=='S'||u->kind=='C') &&
            (value==0. || value==1.)) {
      u->adaptive=value!=0.;
      rr_audio_inline_gate_set_adaptive(&u->gate,u->adaptive,u->offset_db);
   } else if(!strcmp(name,"offset_db") && (u->kind=='G'||u->kind=='S'||u->kind=='C') &&
              value>=3. && value<=36.) {
      u->offset_db=(float)value;
      rr_audio_inline_gate_set_adaptive(&u->gate,u->adaptive,u->offset_db);
   } else if(!strcmp(name,"comfort") && (u->kind=='G'||u->kind=='S'||u->kind=='C') &&
              (value==0. || value==1.)) {
      u->comfort=value!=0.;
      u->gate.comfort_enabled=u->comfort;
   } else return false;
   return true;
}
static bool utility_get(const void *instance,const char *name,double *out) {
   const rr_utility_plugin_t *u=instance;
   if(!u || !name || !out)return false;
   if(!strcmp(name,"score") && u->kind=='V')*out=u->score;
   else if(!strcmp(name,"cos") && u->kind=='V')*out=u->score>=u->threshold;
   else if(!strcmp(name,"reduction_db") && u->kind=='F')*out=u->reduction_db;
   else if(!strcmp(name,"sensitivity") && u->kind=='F')*out=u->sensitivity;
   else if(!strcmp(name,"bypass") && u->kind=='F')*out=u->bypass;
   else if(u->kind=='F' && !strcmp(name,"notch_count"))*out=u->notch.active_count;
   else if(u->kind=='F' && !strcmp(name,"notch_hz"))*out=u->notch.frequency_hz;
   else if(u->kind=='F' && !strcmp(name,"cw_enabled"))*out=u->notch.cw_enabled;
   else if(u->kind=='F' && !strcmp(name,"carrier_enabled"))*out=u->notch.carrier_enabled;
   else if(u->kind=='F' && !strcmp(name,"cw_tail_ms"))*out=u->notch.cw_tail_ms;
   else if(u->kind=='F' && !strcmp(name,"carrier_tail_ms"))*out=u->notch.carrier_tail_ms;
   else if(u->kind=='F' && !strcmp(name,"cw_detect_ms"))*out=u->notch.cw_detect_ms;
   else if(u->kind=='F' && !strcmp(name,"carrier_detect_ms"))*out=u->notch.carrier_detect_ms;
   else if(u->kind=='F' && !strcmp(name,"max_cw"))*out=u->notch.max_cw;
   else if(u->kind=='F' && !strcmp(name,"max_carriers"))*out=u->notch.max_carriers;
   else if(u->kind=='F' && !strncmp(name,"track.",6)) {
      unsigned index=0;char field[32]={0};char extra=0;
      if(sscanf(name,"track.%u.%31[a-z_] %c",&index,field,&extra)!=2 ||
         index>=RR_AUDIO_AUTONOTCH_TRACKS)return false;
      const rr_audio_notch_track_t *t=&u->notch.tracks[index];
      if(!strcmp(field,"hz"))*out=t->hz;
      else if(!strcmp(field,"blend"))*out=t->blend;
      else if(!strcmp(field,"hold_frames"))*out=t->hold_frames;
      else if(!strcmp(field,"mode"))*out=t->mode;
      else if(!strcmp(field,"observed"))*out=t->observed;
      else return false;
   }
   else if(!strcmp(name,"threshold") && u->kind=='V')*out=u->threshold;
   else if(!strcmp(name,"level_db") && u->kind=='C')*out=u->level_db;
   else if(!strcmp(name,"squelch_threshold") && u->kind=='S')*out=u->threshold;
   else if(!strcmp(name,"gate_threshold_db") && u->kind=='G')*out=u->threshold;
   else if(!strcmp(name,"limiter_mode") && u->kind=='L')*out=u->limiter.mode;
   else if(!strcmp(name,"ceiling_db") && u->kind=='L')*out=u->limiter.ceiling_db;
   else if(!strcmp(name,"adaptive") && (u->kind=='G'||u->kind=='S'||u->kind=='C'))*out=u->adaptive;
   else if(!strcmp(name,"offset_db") && (u->kind=='G'||u->kind=='S'||u->kind=='C'))*out=u->offset_db;
   else if(!strcmp(name,"comfort") && (u->kind=='G'||u->kind=='S'||u->kind=='C'))*out=u->comfort;
   else return false;
   return true;
}
static bool utility_save(const void *instance,rr_block_plugin_state_v1_t *state) {
   if(!instance || !state || !state->bytes ||
      state->capacity<sizeof(rr_utility_plugin_t) ||
      sizeof(rr_utility_plugin_t)>RR_BLOCK_PLUGIN_MAX_STATE_BYTES)return false;
   memcpy(state->bytes,instance,sizeof(rr_utility_plugin_t));
   state->format_version=3;
   state->length=sizeof(rr_utility_plugin_t);
   return true;
}
static bool utility_restore(void *instance,const rr_block_plugin_state_v1_t *state) {
   rr_utility_plugin_t *u=instance;
   if(!u || !state || !state->bytes)return false;
   if(state->format_version==3 && state->length==sizeof(*u)) {
      const rr_utility_plugin_t *saved=(const void *)state->bytes;
      if(saved->kind!=u->kind || saved->rate!=u->rate)return false;
      memcpy(u,saved,sizeof(*u));
      return true;
   }
   if(state->format_version==2 &&
      state->length==sizeof(rr_utility_plugin_state_v2_t)) {
      const rr_utility_plugin_state_v2_t *old=(const void *)state->bytes;
      if(old->kind!=u->kind || old->rate!=u->rate)return false;
      memcpy(u,old,sizeof(*old));
      /* Fresh limiter keeps its created defaults; old generations cannot
       * serialize a Limiter instance, as that class did not yet exist. */
      return u->kind!='L';
   }
   if(state->format_version==1 &&
      state->length==sizeof(rr_utility_plugin_state_v1_t)) {
      const rr_utility_plugin_state_v1_t *old=(const void *)state->bytes;
      if(old->kind!=u->kind || old->rate!=u->rate)return false;
      u->threshold=old->threshold;
      u->level_db=old->level_db;
      u->reduction_db=old->reduction_db;
      u->sensitivity=old->sensitivity;
      u->score=old->score;
      u->bypass=old->bypass;
      u->gate=old->gate;
      u->vad=old->vad;
      u->notch=old->notch;
      u->adaptive=u->gate.comfort_adaptive;
      u->comfort=u->gate.comfort_enabled;
      u->offset_db=u->gate.comfort_below_db>=3.f &&
         u->gate.comfort_below_db<=36.f ?
         u->gate.comfort_below_db:15.f;
      return true;
   }
   return false;
}
static const rr_block_plugin_api_v1_t api={
   .abi_version=RR_BLOCK_PLUGIN_ABI_VERSION,
   .struct_size=sizeof(rr_block_plugin_api_v1_t),
#if RRPB_UTILITY_FAMILY == 1
   .provider_id="rrpb:audio",
#elif RRPB_UTILITY_FAMILY == 2
   .provider_id="rrpb:dsp",
#else
   .provider_id="rr-core:utility-dsp",
#endif
   .provider_version="0.1.0",
   .classes=classes,.class_count=sizeof(classes)/sizeof(classes[0]),
   .create=utility_create,.process=utility_process,
   .set_number=utility_set,.get_number=utility_get,
   .save_state=utility_save,.load_state=utility_restore,
   .destroy=free
};
RR_PLUGIN_EXPORT const rr_block_plugin_api_v1_t *
rr_block_plugin_entry_v1(uint32_t version) {
   return version==RR_BLOCK_PLUGIN_ABI_VERSION?&api:NULL;
}

/* Patchbay registry facade around the existing tested processor ABI.
 * This keeps the real processing callbacks rather than replacing them with
 * metadata stubs. The host migration to registry-owned processors is next.
 */
#ifndef RRPB_GENERATION
#error "RRPB_GENERATION is required"
#endif
#ifndef RRPB_SOURCE_REVISION
#define RRPB_SOURCE_REVISION "unknown"
#endif
static const rrpb_block_descriptor rrpb_dsp_classes[] = {
#if RRPB_UTILITY_FAMILY != 1
    { "rr-core:dsp/beep-buster", "Beep Buster", "DSP", 1 },
    { "rr-core:dsp/speech-detector", "Speech Detector", "DSP", 1 },
#endif
#if RRPB_UTILITY_FAMILY != 2
    { "rr-core:audio/squelch", "Squelch", "Audio", 1 },
    { "rr-core:audio/cng", "Comfort Noise Generator", "Audio", 1 },
    { "rr-core:audio/noise-gate", "Noise Gate", "Audio", 1 },
    { "rr-core:audio/limiter", "Limiter / Clipper", "Audio", 1 }
#endif
};
static const rrpb_module_descriptor rrpb_dsp_descriptor = {
    .size=sizeof(rrpb_module_descriptor),
    .abi_version=RRPB_MODULE_ABI_VERSION,
    .abi_fingerprint=RRPB_MODULE_ABI_FINGERPRINT,
#if RRPB_UTILITY_FAMILY == 1
    .module_id="rrpb.audio",
#elif RRPB_UTILITY_FAMILY == 2
    .module_id="rrpb.dsp",
#else
    .module_id="rrpb.utility-dsp",
#endif
    .generation=RRPB_GENERATION,
    .source_revision=RRPB_SOURCE_REVISION,
    .blocks=rrpb_dsp_classes,
    .block_count=sizeof(rrpb_dsp_classes)/sizeof(rrpb_dsp_classes[0])
};
RRPB_EXPORT const rrpb_module_descriptor *rrpb_module_query(void) {
    return &rrpb_dsp_descriptor;
}
