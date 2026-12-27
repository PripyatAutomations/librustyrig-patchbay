/* SPDX-License-Identifier: MIT */
#include <rrpb/handoff.h>
#include <glib.h>
#include <stdio.h>
typedef struct { unsigned pauses,resumes; bool allow; } host;
static bool suspend_graph(void *arg) {
    host *h=arg; h->pauses++; return h->allow;
}
static void resume_graph(void *arg) {
    host *h=arg; h->resumes++;
}
int main(int argc,char **argv) {
    g_assert_cmpint(argc,==,3);
    rrpb_registry *r=rrpb_registry_new(NULL);
    char *error=NULL;
    g_assert_true(rrpb_registry_load(r,argv[1],&error));
    rrpb_live_control node={"gate:NOT",rrpb_registry_acquire(r,"gate:NOT")};
    g_assert_nonnull(node.lease);
    uint64_t before=rrpb_lease_module(node.lease)->generation;
    g_assert_true(rrpb_registry_load(r,argv[2],&error));
    host h={0};
    rrpb_graph_barrier barrier={suspend_graph,resume_graph,&h};
    g_assert_cmpint(rrpb_control_handoff(r,&node,1,&barrier,&error),==,-1);
    g_assert_nonnull(error);g_clear_pointer(&error,g_free);
    g_assert_cmpuint(h.pauses,==,1);g_assert_cmpuint(h.resumes,==,0);
    g_assert_cmpuint(rrpb_lease_module(node.lease)->generation,==,before);
    h.allow=true;
    g_assert_cmpint(rrpb_control_handoff(r,&node,1,&barrier,&error),==,1);
    g_assert_null(error);
    g_assert_cmpuint(h.pauses,==,2);g_assert_cmpuint(h.resumes,==,1);
    g_assert_cmpuint(rrpb_lease_module(node.lease)->generation,>,before);
    const rrpb_control_api_v1 *api=rrpb_lease_control(node.lease);
    double out=-1, mid[]={5};
    g_assert_nonnull(api);
    g_assert_true(api->evaluate("gate:NOT",mid,1,&out));
    g_assert_cmpfloat(out,==,5);
    g_assert_cmpint(rrpb_control_handoff(r,&node,1,&barrier,&error),==,0);
    g_assert_cmpuint(h.pauses,==,2);g_assert_cmpuint(h.resumes,==,1);
    rrpb_lease_release(node.lease);
    g_assert_cmpuint(rrpb_registry_collect(r),==,1);
    rrpb_registry_free(r);
    puts("PASS: hot-reloaded reusable logic operator after PTT-safe graph handoff");
    return 0;
}
