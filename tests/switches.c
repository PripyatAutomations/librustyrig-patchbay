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
   float full_input[960]={0},full_output[8][960]={{0}};
   for(unsigned k=0;k<hq_frames;k++)full_input[k]=.2f;
   const float *full_inputs[8]={0};
   float *full_outputs[8]={0};
   for(unsigned k=0;k<ni;k++)full_inputs[k]=full_input;
   for(unsigned k=0;k<no;k++)full_outputs[k]=full_output[k];
   assert(api->process(sw,full_inputs,ni,full_outputs,no,hq_frames,1,&active));
   assert(active==1u);
   for(unsigned k=0;k<hq_frames;k++)
      assert(fabsf(full_output[0][k]-.2f)<.00001f);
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
static void typed(const rrpb_switch_api_v1 *api,unsigned klass) {
   const rrpb_switch_class *c=&api->classes[klass];
   for (uint32_t signal=1;signal<=12;signal++) {
      rrpb_switch_contract in[8]={{0}},out;
      rrpb_switch_plan plan;
      assert(api->negotiate(c->type_id,in,c->inputs,&out) && !out.signal);
      /* Include graph-defined signals the module has never seen. */
      uint32_t type=signal==12 ? UINT32_C(0xfeedbeef):signal;
      for (unsigned i=0;i<c->inputs;i++)
         in[i]=(rrpb_switch_contract){type,7,44100,1};
      assert(api->negotiate(c->type_id,in,c->inputs,&out));
      assert(out.signal==type && out.rate==44100 && out.format==7);
      const unsigned n=c->inputs>c->outputs?c->inputs:c->outputs;
      for (unsigned k=0;k<n;k++) {
         unsigned sel=c->ab?(k?1000:0):k+1;
         unsigned src=c->inputs==1?0:k,dst=c->outputs==1?0:k;
         assert(api->route(c->type_id,in,c->inputs,1u<<src,sel,false,&plan));
         assert(plan.contract.signal==type && plan.active==(1u<<dst));
         assert(plan.source[dst]==src+1);
         assert(api->route(c->type_id,in,c->inputs,0,sel,false,&plan));
         assert(!plan.active && plan.contract.signal==type);
      }
      if (!c->ab) {
         assert(api->route(c->type_id,in,c->inputs,1,0,false,&plan));
         assert(!plan.active && plan.contract.signal==type);
      } else {
         assert(api->route(c->type_id,in,c->inputs,(1u<<c->inputs)-1,500,true,&plan));
         assert(plan.select_b);
      }
      if (c->inputs>1) {
         in[1].signal=type+1;
         assert(!api->route(c->type_id,in,c->inputs,1,1,false,&plan));
         assert(!plan.active && !plan.contract.signal);
         in[1]=in[0]; in[1].rate=48000;
         assert(!api->negotiate(c->type_id,in,c->inputs,&out));
         /* Every part of the negotiated data contract must agree across
          * connected inputs, not merely the broad signal type and clock. */
         in[1]=in[0]; in[1].format++;
         assert(!api->negotiate(c->type_id,in,c->inputs,&out));
         in[1]=in[0]; in[1].channels++;
         assert(!api->negotiate(c->type_id,in,c->inputs,&out));
         /* Disconnected inputs do not constrain the common contract. */
         in[1]=(rrpb_switch_contract){0};
         assert(api->negotiate(c->type_id,in,c->inputs,&out));
         assert(out.signal==type && out.rate==in[0].rate &&
                out.format==in[0].format && out.channels==in[0].channels);
      }
      memset(in,0,sizeof(in));
      assert(!api->route(c->type_id,in,c->inputs,1,1,false,&plan));
      assert(!plan.active);
      in[0]=(rrpb_switch_contract){type,0,0,0};
      assert(api->negotiate(c->type_id,in,c->inputs,&out) && out.signal==type);
   }
}
typedef struct {
   unsigned calls, output;
   const void *payload;
   size_t bytes;
   rrpb_switch_contract contract;
   bool accept;
} packet_probe;
static bool record_packet(unsigned output,const rrpb_switch_contract *contract,
                          const void *payload,size_t bytes,void *user) {
   packet_probe *p=user;
   p->calls++;
   p->output=output;
   p->contract=*contract;
   p->payload=payload;
   p->bytes=bytes;
   return p->accept;
}
static void forward_packets(const rrpb_lease *lease,unsigned klass) {
   const rrpb_switch_api_v1 *api=rrpb_lease_switch(lease);
   const rrpb_switch_class *c=&api->classes[klass];
   /* Binary, scalar and string payloads are all opaque to the switch. */
   const unsigned char packet[]={0x00,0x80,0xff,0x41,0x00};
   for (uint32_t sig=1;sig<=12;sig++) {
      rrpb_switch_contract in[8]={{0}};
      for (unsigned i=0;i<c->inputs;i++)
         in[i]=(rrpb_switch_contract){sig,0,0,0};
      const unsigned n=c->inputs>c->outputs?c->inputs:c->outputs;
      for (unsigned k=0;k<n;k++) {
         const unsigned input=c->inputs==1?1:k+1;
         const unsigned output=c->outputs==1?1:k+1;
         const unsigned selected=c->ab?(k?1000:0):k+1;
         packet_probe p={.accept=true};
         bool b=false;
         uint32_t mask=UINT32_MAX;
         assert(rrpb_switch_forward(lease,in,c->inputs,input,selected,&b,
                  &in[input-1],packet,sizeof(packet),record_packet,&p,&mask));
         assert(p.calls==1 && p.output==output && p.payload==packet &&
                p.bytes==sizeof(packet) && p.contract.signal==sig);
         assert(mask==(1u<<(output-1)));
         p.calls=0;
         rrpb_switch_contract wrong=in[input-1]; wrong.signal++;
         assert(!rrpb_switch_forward(lease,in,c->inputs,input,selected,&b,
                  &wrong,packet,sizeof(packet),record_packet,&p,&mask));
         assert(!p.calls && !mask);
         /* The final forwarding boundary checks the complete negotiated
          * contract, not only signal identity. */
         wrong=in[input-1]; wrong.format++;
         assert(!rrpb_switch_forward(lease,in,c->inputs,input,selected,&b,
                  &wrong,packet,sizeof(packet),record_packet,&p,&mask));
         assert(!p.calls && !mask);
         wrong=in[input-1]; wrong.rate++;
         assert(!rrpb_switch_forward(lease,in,c->inputs,input,selected,&b,
                  &wrong,packet,sizeof(packet),record_packet,&p,&mask));
         assert(!p.calls && !mask);
         wrong=in[input-1]; wrong.channels++;
         assert(!rrpb_switch_forward(lease,in,c->inputs,input,selected,&b,
                  &wrong,packet,sizeof(packet),record_packet,&p,&mask));
         assert(!p.calls && !mask);
         p.accept=false;
         assert(!rrpb_switch_forward(lease,in,c->inputs,input,selected,&b,
                  &in[input-1],packet,sizeof(packet),record_packet,&p,&mask));
         assert(p.calls==1 && !mask);
         p.calls=0;
         if (!c->ab) {
            assert(rrpb_switch_forward(lease,in,c->inputs,input,0,&b,
                     &in[input-1],packet,sizeof(packet),record_packet,&p,&mask));
            assert(!p.calls && !mask);
         }
      }
   }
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
   for (unsigned i=0;i<4;i++) {
      rrpb_lease *lease=rrpb_registry_acquire(registry,
         i==0?ids[0]:i==1?ids[1]:i==2?"rr-core:audio/a-b-in":"rr-core:audio/a-b-out");
      assert(lease && (rrpb_lease_capabilities(lease)&RRPB_CAP_SWITCH));
      const rrpb_switch_api_v1 *api=rrpb_lease_switch(lease);
      assert(api && api->class_count==4);
      typed(api,i);
      forward_packets(lease,i);
      rrpb_lease_release(lease);
   }
   rrpb_registry_free(registry);
   puts("PASS: 8-way and A/B switches, live masks, hysteresis and handoff state");
   return 0;
}
