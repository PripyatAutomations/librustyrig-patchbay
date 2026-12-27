/* SPDX-License-Identifier: MIT */
#include <rrpb/loader.h>
#include <glib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static const char *const ids[]={
    "rr-core:generator/sine","rr-core:generator/two-tone",
    "rr-core:generator/sweep","rr-core:generator/white",
    "rr-core:generator/pink","rr-core:generator/silence"
};
int main(int argc,char **argv){
    g_assert_cmpint(argc,==,2);
    /* The server and future TUI resolve persisted testgen source IDs
     * through the SDK, never through a second builtin generator palette. */
    for(unsigned i=0;i<G_N_ELEMENTS(ids);i++){
        const char *names[]={"sine","two-tone","sweep","white","pink","silence"};
        char source[64];
        g_snprintf(source,sizeof(source),"testgen:%s:%u",names[i],i+1);
        g_assert_cmpstr(rrpb_generator_type_from_source(source),==,ids[i]);
    }
    g_assert_null(rrpb_generator_type_from_source("testgen:pink:0"));
    g_assert_null(rrpb_generator_type_from_source("testgen:pink:"));
    g_assert_null(rrpb_generator_type_from_source("testgen:pink:3x"));
    g_assert_null(rrpb_generator_type_from_source("testgen:unknown:1"));
    g_assert_null(rrpb_generator_type_from_source("pulse:default"));
    rrpb_registry *r=rrpb_registry_new(NULL);
    char *error=NULL;
    g_assert_true(rrpb_registry_load(r,argv[1],&error));
    for(unsigned i=0;i<G_N_ELEMENTS(ids);i++){
        rrpb_lease *lease=rrpb_registry_acquire(r,ids[i]);
        g_assert_nonnull(lease);
        const rrpb_generator_api_v1 *api=rrpb_lease_generator(lease);
        g_assert_nonnull(api);
        g_assert_true(api->supports(ids[i]));
        void *g=api->create(ids[i],16000,1,i+1);
        g_assert_nonnull(g);
        g_assert_true(api->configure(g,0.25,700,1900,3000,2));
        int16_t samples[320]={0},next[320]={0};
        g_assert_true(api->render(g,samples,320));
        if(i==5){
            for(unsigned k=0;k<320;k++)g_assert_cmpint(samples[k],==,0);
        }else{
            bool nonzero=false;
            for(unsigned k=0;k<320;k++)if(samples[k])nonzero=true;
            g_assert_true(nonzero);
        }
        uint8_t data[1024]={0};
        rr_block_plugin_state_v1_t state={.bytes=data,.capacity=sizeof(data)};
        g_assert_true(api->save_state(g,&state));
        g_assert_cmpuint(state.format_version,==,1);
        void *copy=api->create(ids[i],16000,1,i+1);
        g_assert_nonnull(copy);
        g_assert_true(api->load_state(copy,&state));
        g_assert_true(api->render(g,samples,320));
        g_assert_true(api->render(copy,next,320));
        g_assert_cmpint(memcmp(samples,next,sizeof(samples)),==,0);
        g_assert_false(api->configure(copy,0.25,9000,1900,3000,2));
        api->destroy(copy);
        api->destroy(g);
        rrpb_lease_release(lease);
    }
    g_assert_null(rrpb_registry_acquire(r,"rr-core:generator/other"));
    rrpb_registry_free(r);
    puts("PASS: portable generator flavors, deterministic state migration and DSP");
    return 0;
}
