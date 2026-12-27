// SPDX-License-Identifier: GPL-2.0-only
#include <rrpb/block.runtime.h>
#include <rrpb/audio.processors.h>
#include <gmodule.h>
#include <assert.h>
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
/* Original 16 kHz module layout. Keep this fixture independent of
 * the enlarged current DSP struct, so old snapshots stay loadable. */
typedef struct {
   float window[320], hann[320], goertzel_coeff[61];
   unsigned window_count;
   unsigned candidate_bin, candidate_frames;
   unsigned cadence_bursts, cadence_off_frames;
   unsigned steady_windows, steady_misses;
   unsigned hold_frames;
   float hold_ms;
   float frequency_hz, candidate_hz, steady_hz, blend;
   float b0, b1, b2, a1, a2, z1, z2;
   bool cw_enabled, carrier_enabled;
   float cw_tail_ms, carrier_tail_ms;
   float cw_detect_ms, carrier_detect_ms;
   unsigned max_cw, max_carriers;
   float sensitivity;
   rr_audio_notch_track_t tracks[RR_AUDIO_AUTONOTCH_TRACKS];
   unsigned active_count;
} legacy_notch_t;
/* Layout of generation-1 audio/DSP instances, before the adaptive
 * control-policy fields moved into the standalone module state. */
typedef struct {
   char kind;
   uint32_t rate;
   float threshold, level_db, reduction_db, sensitivity, score;
   bool bypass;
   rr_audio_inline_gate_t gate;
   rr_speech_detector_t vad;
   legacy_notch_t notch;
} test_utility_state_v1_t;
typedef struct {
   char kind;
   uint32_t rate;
   float threshold,level_db,reduction_db,sensitivity,score;
   bool bypass,adaptive,comfort;
   float offset_db;
   rr_audio_inline_gate_t gate;
   rr_speech_detector_t vad;
   legacy_notch_t notch;
} test_utility_state_v2_t;
typedef struct {
   char kind;
   uint32_t rate;
   float threshold,level_db,reduction_db,sensitivity,score;
   bool bypass,adaptive,comfort;
   float offset_db;
   rr_audio_inline_gate_t gate;
   rr_speech_detector_t vad;
   legacy_notch_t notch;
   rr_audio_limiter_t limiter;
} test_utility_state_v3_t;
int main(int argc,char **argv) {
   assert((argc==2 || argc==3) && g_module_supported());
   unsigned expected=argc==3?(unsigned)atoi(argv[2]):5;
   GModule *m=g_module_open(argv[1],G_MODULE_BIND_LOCAL);
   if(!m) { fprintf(stderr,"%s\n",g_module_error()); return 1; }
   rr_block_plugin_entry_v1_fn entry=NULL;
   assert(g_module_symbol(m,"rr_block_plugin_entry_v1",(gpointer*)&entry));
   assert(entry && entry(99)==NULL);
   const rr_block_plugin_api_v1_t *api=entry(RR_BLOCK_PLUGIN_ABI_VERSION);
   assert(api && api->abi_version==1 && api->struct_size==sizeof(*api));
   assert(api->class_count==expected && api->create && api->process &&
          api->save_state && api->load_state && api->destroy);
   for(uint32_t i=0;i<api->class_count;i++) {
      const rr_block_plugin_class_v1_t *klass=&api->classes[i];
      rr_block_plugin_instance_v1_t spec={"test.utility.1",16000,1};
      void *old=api->create(klass->type_id,&spec);
      void *fresh=api->create(klass->type_id,&spec);
      assert(old && fresh);
      if (!strcmp(api->provider_id, "rrpb:filters")) {
         double hz=0.,q=0.;
         assert(api->set_number(old,"frequency_hz",2400.));
         assert(api->set_number(old,"q",1.25));
         assert(api->get_number(old,"frequency_hz",&hz) && hz==2400.);
         assert(api->get_number(old,"q",&q) && q==1.25);
         assert(!api->set_number(old,"q",-1.));
         assert(!api->set_number(old,"frequency_hz",NAN));
         assert(api->set_number(old,"reset",1.));
         assert(api->get_number(old,"frequency_hz",&hz) && hz==2400.);
         assert(api->get_number(old,"q",&q) && q==1.25);
      }
      if (!strcmp(klass->type_id,"rr-core:audio/squelch") ||
          !strcmp(klass->type_id,"rr-core:audio/noise-gate") ||
          !strcmp(klass->type_id,"rr-core:audio/cng")) {
         double result=0.;
         assert(api->set_number(old,"adaptive",1.));
         assert(api->set_number(old,"offset_db",20.));
         assert(api->set_number(old,"comfort",0.));
         assert(api->get_number(old,"adaptive",&result) && result==1.);
         assert(api->get_number(old,"offset_db",&result) && result==20.);
         assert(api->get_number(old,"comfort",&result) && result==0.);
         assert(!api->set_number(old,"offset_db",100.));
         if (!strcmp(klass->type_id,"rr-core:audio/squelch")) {
            assert(api->set_number(old,"squelch_threshold",.45));
            assert(api->get_number(old,"squelch_threshold",&result) &&
                   fabs(result-.45)<.00001);
         } else if (!strcmp(klass->type_id,"rr-core:audio/noise-gate")) {
            assert(api->set_number(old,"gate_threshold_db",-38.));
            assert(api->get_number(old,"gate_threshold_db",&result) &&
                   fabs(result+38.)<.00001);
            assert(!api->set_number(old,"gate_threshold_db",4.));
         } else {
            assert(api->set_number(old,"level_db",-45.));
            assert(api->get_number(old,"level_db",&result) && result==-45.);
         }
      }
      if ((!strcmp(api->provider_id,"rrpb:audio") ||
           !strcmp(api->provider_id,"rrpb:dsp")) &&
          strcmp(klass->type_id,"rr-core:audio/limiter") &&
          strcmp(klass->type_id,"rr-core:audio/noise-source")) {
         test_utility_state_v1_t legacy={0};
         legacy.rate=16000;
         legacy.kind=!strcmp(klass->type_id,"rr-core:audio/squelch") ? 'S' :
                     !strcmp(klass->type_id,"rr-core:audio/noise-gate") ? 'G' :
                     !strcmp(klass->type_id,"rr-core:audio/cng") ? 'C' :
                     !strcmp(klass->type_id,"rr-core:dsp/speech-detector") ? 'V' : 'F';
         legacy.threshold=legacy.kind=='S' ? .6f : .5f;
         legacy.level_db=-48.f;
         legacy.reduction_db=30.f;
         legacy.sensitivity=5.f;
         /* This is a serialized ABI fixture, not an executable old
          * processor. The test binary must not link hidden DSP symbols
          * owned exclusively by the installed module. */
         legacy.gate.comfort_enabled=legacy.kind=='C';
         legacy.gate.comfort_adaptive=legacy.kind!='C';
         legacy.gate.comfort_below_db=15.f;
         rr_block_plugin_state_v1_t oldstate={
            .format_version=1,.length=sizeof(legacy),
            .capacity=sizeof(legacy),.bytes=(uint8_t *)&legacy
         };
         assert(api->load_state(fresh,&oldstate));
         oldstate.length--;
         assert(!api->load_state(fresh,&oldstate));
         test_utility_state_v2_t v2={0};
         v2.kind=legacy.kind;
         v2.rate=16000;
         v2.adaptive=true;
         v2.offset_db=15.f;
         rr_block_plugin_state_v1_t state2={
            .format_version=2,.length=sizeof(v2),
            .capacity=sizeof(v2),.bytes=(uint8_t *)&v2
         };
         assert(api->load_state(fresh,&state2));
      }
      if (!strcmp(klass->type_id,"rr-core:audio/noise-source")) {
         /* The source follows each exact PCM clock without resampling. */
         for(unsigned i=0;i<3;i++) {
            unsigned rate=(unsigned[]){16000,44100,48000}[i];
            rr_block_plugin_instance_v1_t cfg={"test.cng.hq",rate,1};
            void *source=api->create(klass->type_id,&cfg);
            assert(source);
            assert(api->set_number(source,"level_db",-45.));
            double level=0.;
            assert(api->get_number(source,"level_db",&level) && level==-45.);
            unsigned count=rate/50u;
            float silence[960]={0}, pcm[960]={0};
            assert(api->process(source,silence,pcm,count,0.f));
            for(unsigned n=0;n<count;n++)assert(pcm[n]==0.f);
            assert(api->process(source,silence,pcm,count,1.f));
            for(unsigned n=0;n<count;n++)assert(isfinite(pcm[n]));
            api->destroy(source);
         }
      }
      if (!strcmp(klass->type_id,"rr-core:audio/limiter")) {
         double result=0.;
         assert(api->set_number(old,"limiter_mode",2.));
         assert(api->set_number(old,"ceiling_db",-12.));
         assert(api->get_number(old,"limiter_mode",&result) && result==2.);
         assert(api->get_number(old,"ceiling_db",&result) && result==-12.);
         assert(!api->set_number(old,"limiter_mode",3.));
         assert(!api->set_number(old,"ceiling_db",2.));
      }
      if (!strcmp(klass->type_id,"rr-core:dsp/beep-buster")) {
         /* A generation-3 snapshot with the old 320-sample detector
          * must survive the v4 rate-aware state transition. */
         test_utility_state_v3_t legacy_v3={0};
         legacy_v3.kind='F';
         legacy_v3.rate=16000;
         legacy_v3.reduction_db=55.f;
         legacy_v3.sensitivity=6.f;
         legacy_v3.notch.cw_enabled=true;
         legacy_v3.notch.carrier_enabled=true;
         legacy_v3.notch.cw_tail_ms=7000.f;
         legacy_v3.notch.carrier_tail_ms=30000.f;
         legacy_v3.notch.cw_detect_ms=60.f;
         legacy_v3.notch.carrier_detect_ms=400.f;
         legacy_v3.notch.max_cw=4;
         legacy_v3.notch.max_carriers=2;
         legacy_v3.notch.sensitivity=6.f;
         rr_block_plugin_state_v1_t previous={
            .format_version=3,.length=sizeof(legacy_v3),
            .capacity=sizeof(legacy_v3),.bytes=(uint8_t *)&legacy_v3
         };
         assert(api->load_state(fresh,&previous));
         double preserved=0.;
         assert(api->get_number(fresh,"sensitivity",&preserved));
         assert(preserved==6.);
         assert(api->get_number(fresh,"cw_tail_ms",&preserved));
         assert(preserved==7000.);
         previous.length--;
         assert(!api->load_state(fresh,&previous));
      }
      if (!strcmp(klass->type_id,"rr-core:dsp/beep-buster")) {
         double value=0.;
         assert(api->set_number(old,"sensitivity",7.));
         assert(api->set_number(old,"reduction_db",60.));
         assert(api->set_number(old,"cw_enabled",1.));
         assert(api->set_number(old,"carrier_enabled",0.));
         assert(api->set_number(old,"cw_tail_ms",800.));
         assert(api->set_number(old,"carrier_tail_ms",3000.));
         assert(api->set_number(old,"cw_detect_ms",150.));
         assert(api->set_number(old,"carrier_detect_ms",400.));
         assert(api->set_number(old,"max_cw",3.));
         assert(api->set_number(old,"max_carriers",1.));
         assert(api->get_number(old,"max_cw",&value) && value==3.);
         assert(api->get_number(old,"cw_tail_ms",&value) && value==800.);
         assert(api->get_number(old,"notch_count",&value) && value==0.);
         assert(api->get_number(old,"track.0.hz",&value) && value==0.);
         assert(api->get_number(old,"track.5.hold_frames",&value) && value==0.);
         assert(!api->get_number(old,"track.6.hz",&value));
         assert(!api->set_number(old,"max_cw",5.));
         assert(!api->set_number(old,"carrier_tail_ms",NAN));
         assert(api->set_number(old,"bypass",1.));
      }
      if (!strcmp(klass->type_id,"rr-core:dsp/tone-detector")) {
         /* The detector is native at every clock. Its process() returns
          * successful PCM handling even when DETECT is false. */
         for(unsigned ri=0;ri<3;ri++) {
            const unsigned rate=(unsigned[]){16000,44100,48000}[ri];
            rr_block_plugin_instance_v1_t tone_cfg={"test.tone",rate,1};
            void *tone=api->create(klass->type_id,&tone_cfg);
            assert(tone);
            assert(api->set_number(tone,"frequency_hz",1000.));
            assert(api->set_number(tone,"tolerance_hz",60.));
            assert(api->set_number(tone,"minimum_dbfs",-50.));
            assert(api->set_number(tone,"minimum_purity",.25));
            float pcm_in[320],pcm_out[320];
            double detected=0.,valid=0.,found_hz=0.,until=0.;
            assert(api->get_number(tone,"samples_until_analysis",&until));
            assert(until>=1. && until<=rate);
            /* The countdown must advance without exposing DSP struct fields
             * to server consumers or requiring a builtin detector copy. */
            unsigned step=(unsigned)fmin(until-1.,32.);
            if(step) {
               for(unsigned k=0;k<step;k++)pcm_in[k]=0.f;
               assert(api->process(tone,pcm_in,pcm_out,step,0.f));
               double remaining=0.;
               assert(api->get_number(tone,"samples_until_analysis",&remaining));
               assert(remaining==until-step);
            }
            for(unsigned b=0;b<35;b++) {
               for(unsigned k=0;k<320;k++)
                  pcm_in[k]=.3f*sinf((float)(6.283185307179586*1000.*
                                           (double)(b*320u+k)/rate));
               assert(api->process(tone,pcm_in,pcm_out,320,0.f));
               for(unsigned k=0;k<320;k++)
                  assert(fabsf(pcm_in[k]-pcm_out[k])<1e-6f);
            }
            assert(api->get_number(tone,"valid",&valid) && valid);
            assert(api->get_number(tone,"detected",&detected) && detected);
            assert(api->get_number(tone,"detected_hz",&found_hz));
            assert(fabs(found_hz-1000.)<40.);
            assert(api->set_number(tone,"reset",1.));
            assert(api->get_number(tone,"valid",&valid) && !valid);
            assert(!api->set_number(tone,"tolerance_hz",800.));
            api->destroy(tone);
         }
      }
      float in[320]={0},out[320]={0};
      for(size_t k=0;k<320;k++) in[k]=.1f*sinf((float)k*.05f);
      assert(api->process(old,in,out,320,.5f));
      for(size_t k=0;k<320;k++) assert(isfinite(out[k]));
      uint8_t buf[RR_BLOCK_PLUGIN_MAX_STATE_BYTES];
      rr_block_plugin_state_v1_t state={.bytes=buf,.capacity=sizeof(buf)};
      assert(api->save_state(old,&state));
      assert(state.format_version && state.length && state.length<=sizeof(buf));
      assert(api->load_state(fresh,&state));
      assert(api->process(fresh,in,out,320,.5f));
      for(size_t k=0;k<320;k++) assert(isfinite(out[k]));
      /* A single 20 ms 48 kHz frame must be accepted as one callback.
       * A 20 ms 44.1 kHz frame has exactly 882 samples. */
      for(unsigned ri=0;ri<2;ri++) {
         const unsigned rate=ri?48000u:44100u;
         rr_block_plugin_instance_v1_t hq_cfg={"test.utility.hq",rate,1};
         void *hq=api->create(klass->type_id,&hq_cfg);
         assert(hq);
         float audio_in[961]={0},audio_out[961]={0};
         const unsigned frames=rate/50u;
         for(unsigned k=0;k<frames;k++)
            audio_in[k]=.1f*sinf((float)k*.05f);
         assert(api->process(hq,audio_in,audio_out,frames,.5f));
         for(unsigned k=0;k<frames;k++)assert(isfinite(audio_out[k]));
         assert(!api->process(hq,audio_in,audio_out,961,.5f));
         api->destroy(hq);
      }
      api->destroy(old);api->destroy(fresh);
      if (!strcmp(klass->type_id,"rr-core:dsp/beep-buster")) {
         assert(klass->rate_min==16000 && klass->rate_max==48000);
         for(unsigned ri=0;ri<2;ri++) {
            const unsigned rate=ri?48000u:44100u;
            rr_block_plugin_instance_v1_t cfg={"test.beep.hq",rate,1};
            void *hq=api->create(klass->type_id,&cfg);
            assert(hq);
            assert(api->set_number(hq,"reduction_db",60.));
            assert(api->set_number(hq,"carrier_detect_ms",100.));
            float input[320],output[320];
            for(unsigned block=0;block<rate*2u/320u;block++) {
               for(unsigned k=0;k<320;k++) {
                  const double t=(double)(block*320u+k)/rate;
                  input[k]=.25f*sinf((float)(6.283185307179586*1000.*t));
               }
               assert(api->process(hq,input,output,320,0.f));
               for(unsigned k=0;k<320;k++)assert(isfinite(output[k]));
            }
            double count=0.,hz=0.;
            assert(api->get_number(hq,"notch_count",&count));
            assert(api->get_number(hq,"notch_hz",&hz));
            assert(count>0. && fabs(hz-1000.)<40.);
            api->destroy(hq);
         }
      }
   }
   assert(g_module_close(m));
   puts("PASS: four utility providers load, process and restore state");
   return 0;
}
