/* SPDX-License-Identifier: MIT */
#include <rrpb/handoff.h>
#include <glib.h>
#include <stdio.h>
#include <string.h>
typedef struct {bool allow;unsigned pauses,resumes;} host;
static bool pause_graph(void *p){host *h=p;h->pauses++;return h->allow;}
static void resume_graph(void *p){host *h=p;h->resumes++;}
int main(int argc,char **argv){
    g_assert_cmpint(argc,==,3);
    rrpb_registry *r=rrpb_registry_new(NULL);
    char *error=NULL;
    g_assert_true(rrpb_registry_load(r,argv[1],&error));
    rrpb_live_generator node={
        .type_id="rr-core:generator/sine",.rate=16000,.channels=1,.seed=10
    };
    node.lease=rrpb_registry_acquire(r,node.type_id);
    g_assert_nonnull(node.lease);
    const rrpb_generator_api_v1 *api=rrpb_lease_generator(node.lease);
    g_assert_nonnull(api);
    node.instance=api->create(node.type_id,node.rate,node.channels,node.seed);
    g_assert_nonnull(node.instance);
    g_assert_true(api->configure(node.instance,.2,700,1900,3000,5));
    int16_t before[320],after[320],expected[320];
    g_assert_true(api->render(node.instance,before,320));
    uint8_t state_bytes[512]={0};
    rr_block_plugin_state_v1_t saved={
       .bytes=state_bytes,.capacity=sizeof(state_bytes)
    };
    g_assert_true(api->save_state(node.instance,&saved));
    void *copy=api->create(node.type_id,node.rate,node.channels,node.seed);
    g_assert_nonnull(copy);
    g_assert_true(api->load_state(copy,&saved));
    g_assert_true(api->render(copy,expected,320));
    api->destroy(copy);
    const uint64_t first=rrpb_lease_module(node.lease)->generation;
    g_assert_true(rrpb_registry_load(r,argv[2],&error));
    host h={0};rrpb_graph_barrier barrier={pause_graph,resume_graph,&h};
    g_assert_cmpint(rrpb_generator_handoff(r,&node,1,&barrier,&error),==,-1);
    g_clear_pointer(&error,g_free);
    g_assert_cmpuint(rrpb_lease_module(node.lease)->generation,==,first);
    h.allow=true;
    g_assert_cmpint(rrpb_generator_handoff(r,&node,1,&barrier,&error),==,1);
    g_assert_null(error);
    g_assert_cmpuint(rrpb_lease_module(node.lease)->generation,>,first);
    api=rrpb_lease_generator(node.lease);
    g_assert_true(api->render(node.instance,after,320));
    g_assert_cmpint(memcmp(after,expected,sizeof(after)),==,0);
    g_assert_cmpint(rrpb_generator_handoff(r,&node,1,&barrier,&error),==,0);
    g_assert_cmpuint(h.resumes,==,1);
    api->destroy(node.instance);
    rrpb_lease_release(node.lease);
    g_assert_cmpuint(rrpb_registry_collect(r),==,1);
    rrpb_registry_free(r);
    puts("PASS: waveform history survives PTT-safe generation replacement");
    return 0;
}
