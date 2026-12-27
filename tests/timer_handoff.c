/* SPDX-License-Identifier: MIT */
#include <rrpb/handoff.h>
#include <glib.h>
#include <stdio.h>
typedef struct {bool allow;unsigned pauses,resumes;} host;
static bool suspend_graph(void *arg){
    host *h=arg;h->pauses++;return h->allow;
}
static void resume_graph(void *arg){
    host *h=arg;h->resumes++;
}
int main(int argc,char **argv){
    g_assert_cmpint(argc,==,3);
    rrpb_registry *r=rrpb_registry_new(NULL);
    char *err=NULL;
    g_assert_true(rrpb_registry_load(r,argv[1],&err));
    rrpb_live_timer node={0};
    node.type_id="timer:repeat";
    node.lease=rrpb_registry_acquire(r,node.type_id);
    g_assert_nonnull(node.lease);
    const rrpb_timer_api_v1 *api=rrpb_lease_timer(node.lease);
    g_assert_nonnull(api);
    g_assert_true(api->reset(node.type_id,&node.state));
    g_assert_true(api->arm(node.type_id,&node.state,100,20));
    bool fired=false;
    g_assert_true(api->tick(node.type_id,&node.state,100,&fired));
    g_assert_true(fired);
    g_assert_cmpint(node.state.next_ms,==,120);
    uint64_t first=rrpb_lease_module(node.lease)->generation;
    g_assert_true(rrpb_registry_load(r,argv[2],&err));
    host h={0};
    rrpb_graph_barrier b={suspend_graph,resume_graph,&h};
    g_assert_cmpint(rrpb_timer_handoff(r,&node,1,&b,&err),==,-1);
    g_clear_pointer(&err,g_free);
    g_assert_cmpuint(rrpb_lease_module(node.lease)->generation,==,first);
    g_assert_cmpint(node.state.next_ms,==,120);
    h.allow=true;
    g_assert_cmpint(rrpb_timer_handoff(r,&node,1,&b,&err),==,1);
    g_assert_null(err);
    g_assert_cmpuint(rrpb_lease_module(node.lease)->generation,>,first);
    g_assert_cmpuint(h.resumes,==,1);
    g_assert_cmpint(node.state.next_ms,==,120);
    g_assert_cmpuint(node.state.fires,==,1);
    api=rrpb_lease_timer(node.lease);
    g_assert_true(api->tick(node.type_id,&node.state,180,&fired));
    g_assert_true(fired);
    g_assert_cmpint(node.state.next_ms,==,200);
    g_assert_cmpuint(node.state.fires,==,2);
    g_assert_cmpint(rrpb_timer_handoff(r,&node,1,&b,&err),==,0);
    g_assert_cmpuint(h.resumes,==,1);
    rrpb_lease_release(node.lease);
    g_assert_cmpuint(rrpb_registry_collect(r),==,1);
    rrpb_registry_free(r);
    puts("PASS: PTT-safe live timer generation swap preserves deadlines and state");
    return 0;
}
