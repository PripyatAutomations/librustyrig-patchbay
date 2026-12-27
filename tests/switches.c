// SPDX-License-Identifier: GPL-2.0-only
#include <rrpb/loader.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static void one(const rrpb_pcm_multiport_api_v1_t *api,unsigned klass,
                unsigned rate) {
   const rrpb_pcm_multiport_class_v1_t *c=&api->classes[klass];
   rr_block_plugin_instance_v1_t config={"test.switch",rate,1};
   void *sw=api->create(c->type_id,&config);
   assert(sw);
   const unsigned ni=c->pcm_inputs,no=c->pcm_outputs;
   float source[8][320],sink[8][320];
   const float *inputs[8]={0};
   float *outputs[8]={0};
   for(unsigned i=0;i<ni;i++) {
      inputs[i]=source[i];
      for(unsigned k=0;k<320;k++)source[i][k]=.01f*(float)(i+1);
   }
   for(unsigned i=0;i<no;i++)outputs[i]=sink[i];
   for(unsigned selected=0;selected<=8;selected++) {
      uint32_t active=UINT32_MAX;
      for(unsigned k=0;k<no;k++)
         for(unsigned j=0;j<320;j++)sink[k][j]=NAN;
      assert(api->process(sw,inputs,ni,outputs,no,320,selected,&active));
      assert(active==(selected ? (UINT32_C(1)<<(klass==0 ? selected-1:0)) : 0));
      for(unsigned k=0;k<no;k++)for(unsigned j=0;j<320;j++) {
         const float expected=selected && (klass==0 ? k==selected-1 : k==0) ?
             (klass==0 ? source[0][j] : source[selected-1][j]) : 0.f;
         assert(sink[k][j]==expected);
      }
   }
   /* An unplugged selected input cannot imply a live output. */
   const unsigned sel=3,src=klass==0 ? 0 : sel-1;
   inputs[src]=NULL;
   uint32_t active=UINT32_MAX;
   assert(api->process(sw,inputs,ni,outputs,no,320,sel,&active));
   assert(!active);
   for(unsigned k=0;k<no;k++)for(unsigned j=0;j<320;j++)
      assert(sink[k][j]==0.f);
   inputs[src]=source[src];
   /* Host may allocate scratch only for the chosen outlet. Inactive
    * sockets are absent, not claimed live merely because they are zero. */
   if(klass==0) {
      float *sparse[8]={0};
      sparse[2]=sink[2];
      assert(api->process(sw,inputs,ni,sparse,no,320,3,&active));
      assert(active==(UINT32_C(1)<<2));
      assert(sink[2][0]==source[0][0]);
      sparse[2]=NULL;
      assert(!api->process(sw,inputs,ni,sparse,no,320,3,&active));
      assert(api->process(sw,inputs,ni,sparse,no,320,0,&active));
      assert(active==0);
   }
   assert(!api->process(sw,inputs,ni,outputs,no,320,9,&active));
   assert(!api->process(sw,inputs,ni,outputs,no,961,1,&active));
   /* Full 20 ms LQ/HQ callbacks, not just 320-frame 16k slices. */
   const unsigned hq_frames=rate/50u;
   float full_input[960]={0},full_output[960]={0};
   for(unsigned k=0;k<hq_frames;k++)full_input[k]=.2f;
   const float *full_inputs[8]={0};
   float *full_outputs[8]={0};
   for(unsigned k=0;k<ni;k++)full_inputs[k]=full_input;
   for(unsigned k=0;k<no;k++)full_outputs[k]=full_output;
   assert(api->process(sw,full_inputs,ni,full_outputs,no,hq_frames,1,&active));
   assert(active==(klass==0?1u:1u));
   for(unsigned k=0;k<hq_frames;k++)
      assert(fabsf(full_output[k]-.2f)<.00001f);
   assert(!api->process(sw,inputs,ni-1,outputs,no,320,1,&active));
   assert(!api->process(sw,inputs,ni,outputs,no-1,320,1,&active));
   uint8_t bytes[RR_BLOCK_PLUGIN_MAX_STATE_BYTES];
   rr_block_plugin_state_v1_t state={.bytes=bytes,.capacity=sizeof(bytes)};
   assert(api->save_state(sw,&state));
   assert(state.format_version==2 && state.length>0);
   void *again=api->create(c->type_id,&config);
   assert(again && api->load_state(again,&state));
   state.format_version++;
   assert(!api->load_state(again,&state));
   state.format_version--;
   api->destroy(again);
   api->destroy(sw);
}
/* A/B switches accept normalized CV (0..1000) with hysteresis and
 * a stateful 5ms crossfade. Both outputs remain graph-live on A/B Out. */
static void ab(const rrpb_pcm_multiport_api_v1_t *api,unsigned klass,
               unsigned rate) {
   const rrpb_pcm_multiport_class_v1_t *c=&api->classes[klass];
   rr_block_plugin_instance_v1_t cfg={"test.ab",rate,1};
   void *sw=api->create(c->type_id,&cfg);
   assert(sw);
   float a[320],b[320],left[320],right[320];
   for(unsigned k=0;k<320;k++){a[k]=.25f;b[k]=.75f;}
   const float *inputs[2]={a,b};
   float *outputs[2]={left,right};
   unsigned ni=klass==2?2:1,no=klass==2?1:2;
   uint32_t live=0;
   assert(api->process(sw,inputs,ni,outputs,no,320,0,&live));
   assert(live==(klass==2?1u:3u));
   assert(fabsf(left[319]-.25f)<.001f);
   if(klass==3)assert(fabsf(right[319])<.001f);
   assert(api->process(sw,inputs,ni,outputs,no,320,1000,&live));
   assert(fabsf(left[319]-(klass==2?.75f:0.f))<.001f);
   if(klass==3)assert(fabsf(right[319]-.25f)<.001f);
   /* 500 is within the hysteresis band: retain the B selection. */
   assert(api->process(sw,inputs,ni,outputs,no,320,500,&live));
   assert(fabsf(left[319]-(klass==2?.75f:0.f))<.001f);
   assert(!api->process(sw,inputs,ni,outputs,no,320,1001,&live));
   uint8_t bytes[RR_BLOCK_PLUGIN_MAX_STATE_BYTES]={0};
   rr_block_plugin_state_v1_t state={.bytes=bytes,.capacity=sizeof(bytes)};
   assert(api->save_state(sw,&state));
   assert(state.format_version==2);
   void *restored=api->create(c->type_id,&cfg);
   assert(restored && api->load_state(restored,&state));
   assert(api->process(restored,inputs,ni,outputs,no,320,500,&live));
   assert(fabsf(left[319]-(klass==2?.75f:0.f))<.001f);
   api->destroy(restored);
   api->destroy(sw);
}
int main(int argc,char **argv) {
   assert(argc==2);
   rrpb_registry *registry=rrpb_registry_new(NULL);
   assert(registry);
   char *error=NULL;
   assert(rrpb_registry_load(registry,argv[1],&error));
   assert(!error);
   const char *ids[]={"rr-core:audio/output-switch-1x8",
                      "rr-core:audio/input-switch-8x1"};
   for(unsigned i=0;i<2;i++) {
      rrpb_lease *lease=rrpb_registry_acquire(registry,ids[i]);
      assert(lease);
      assert(rrpb_lease_runtime(lease)==NULL);
      const rrpb_pcm_multiport_api_v1_t *api=rrpb_lease_multiport(lease);
      assert(api && api->class_count==4);
      for(unsigned k=0;k<2;k++)one(api,i,k==0 ? 16000u:48000u);
      one(api,i,44100u);
      rrpb_lease_release(lease);
   }
   for(unsigned i=2;i<4;i++) {
      rrpb_lease *lease=rrpb_registry_acquire(registry,
         i==2?"rr-core:audio/a-b-in":"rr-core:audio/a-b-out");
      assert(lease);
      const rrpb_pcm_multiport_api_v1_t *api=rrpb_lease_multiport(lease);
      assert(api && api->class_count==4);
      for(unsigned r=0;r<3;r++)
         ab(api,i,(unsigned[]){16000u,44100u,48000u}[r]);
      rrpb_lease_release(lease);
   }
   rrpb_registry_free(registry);
   puts("PASS: 8-way and A/B switches, live masks, hysteresis and handoff state");
   return 0;
}
