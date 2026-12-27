// SPDX-License-Identifier: MIT
#include <rrpb/handoff.h>
#include <glib.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {
   unsigned suspended,resumed;
   bool allow;
} guard;
static bool suspend_graph(void *arg) {
   guard *g=arg;
   g->suspended++;
   return g->allow;
}
static void resume_graph(void *arg) {
   guard *g=arg;
   g->resumed++;
}
int main(int argc,char **argv) {
   assert(argc==3);
   rrpb_registry *r=rrpb_registry_new(NULL);
   assert(r);
   char *error=NULL;
   assert(rrpb_registry_load(r,argv[1],&error));
   assert(!error);
   const char *id="rr-core:audio/output-switch-1x8";
   rrpb_live_multiport live={0};
   live.type_id=id;
   live.config=(rr_block_plugin_instance_v1_t){"test.switch.1",48000,1};
   live.lease=rrpb_registry_acquire(r,id);
   assert(live.lease);
   const rrpb_pcm_multiport_api_v1_t *api=rrpb_lease_multiport(live.lease);
   assert(api);
   live.instance=api->create(id,&live.config);
   assert(live.instance);
   assert(rrpb_registry_load(r,argv[2],&error));
   assert(!error);
   guard g={.allow=false};
   rrpb_graph_barrier barrier={suspend_graph,resume_graph,&g};
   assert(rrpb_multiport_handoff(r,&live,1,&barrier,&error)==-1);
   assert(error && strstr(error,"suspension"));
   g_free(error);
   error=NULL;
   assert(g.suspended==1 && g.resumed==0);
   assert(rrpb_lease_multiport(live.lease)==api);
   g.allow=true;
   assert(rrpb_multiport_handoff(r,&live,1,&barrier,&error)==1);
   assert(!error && g.suspended==2 && g.resumed==1);
   assert(rrpb_lease_multiport(live.lease)!=api);
   /* No-op retry must not stop/resume graph callbacks. */
   assert(rrpb_multiport_handoff(r,&live,1,&barrier,&error)==0);
   assert(g.suspended==2 && g.resumed==1);
   const rrpb_pcm_multiport_api_v1_t *newapi=rrpb_lease_multiport(live.lease);
   float input[32]={0},output[32]={0};
   input[0]=.125f;
   const float *inputs[1]={input};
   float *outputs[8]={0};
   outputs[3]=output;
   uint32_t active=0;
   assert(newapi->process(live.instance,inputs,1,outputs,8,32,4,&active));
   assert(active==(1u<<3) && output[0]==.125f);
   newapi->destroy(live.instance);
   rrpb_lease_release(live.lease);
   assert(rrpb_registry_collect(r)==1);
   rrpb_registry_free(r);
   puts("PASS: quiesced multiport handoff, TX refusal and old generation retirement");
   return 0;
}
