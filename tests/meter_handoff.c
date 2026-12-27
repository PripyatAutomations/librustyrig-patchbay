/* SPDX-License-Identifier: MIT */
#include <rrpb/handoff.h>
#include <glib.h>
#include <stdio.h>
typedef struct {bool permit;unsigned pauses,resumes;} host;
static bool pause(void *ctx) {host *h=ctx;h->pauses++;return h->permit;}
static void resume(void *ctx) {host *h=ctx;h->resumes++;}
int main(int argc,char **argv) {
    g_assert_cmpint(argc,==,3);
    rrpb_registry *r=rrpb_registry_new(NULL);
    char *error=NULL;
    g_assert_true(rrpb_registry_load(r,argv[1],&error));
    rrpb_live_meter live={"meter:voltage",rrpb_registry_acquire(r,"meter:voltage")};
    g_assert_nonnull(live.lease);
    uint64_t gen=rrpb_lease_module(live.lease)->generation;
    rrpb_meter_sample_v1 sample={.size=sizeof(sample)};
    g_assert_true(rrpb_lease_meter(live.lease)->cv(7.5,true,&sample));
    g_assert_cmpfloat(sample.volts,==,7.5);
    g_assert_true(rrpb_registry_load(r,argv[2],&error));
    host h={0};rrpb_graph_barrier barrier={pause,resume,&h};
    g_assert_cmpint(rrpb_meter_handoff(r,&live,1,&barrier,&error),==,-1);
    g_clear_pointer(&error,g_free);
    g_assert_cmpuint(rrpb_lease_module(live.lease)->generation,==,gen);
    h.permit=true;
    g_assert_cmpint(rrpb_meter_handoff(r,&live,1,&barrier,&error),==,1);
    g_assert_null(error);
    g_assert_cmpuint(rrpb_lease_module(live.lease)->generation,>,gen);
    g_assert_cmpuint(h.resumes,==,1);
    g_assert_cmpfloat(sample.volts,==,7.5);
    g_assert_true(rrpb_lease_meter(live.lease)->cv(5.,true,&sample));
    g_assert_cmpfloat(sample.volts,==,5.);
    g_assert_cmpint(rrpb_meter_handoff(r,&live,1,&barrier,&error),==,0);
    rrpb_lease_release(live.lease);
    g_assert_cmpuint(rrpb_registry_collect(r),==,1);
    rrpb_registry_free(r);
    puts("PASS: meter swap preserves graph-owned snapshot without restart");
    return 0;
}
