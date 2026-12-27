/* SPDX-License-Identifier: MIT */
#include <rrpb/handoff.h>
#include <glib.h>
#include <string.h>
typedef struct {
    rrpb_lease *next;
    const rrpb_generator_api_v1 *old_api,*next_api;
    void *prepared;
} prepared;
static void cleanup(prepared *p,size_t count){
    if(!p)return;
    for(size_t i=0;i<count;i++){
        if(p[i].prepared)p[i].next_api->destroy(p[i].prepared);
        rrpb_lease_release(p[i].next);
    }
    g_free(p);
}
int rrpb_generator_handoff(rrpb_registry *r,rrpb_live_generator *nodes,
                           size_t count,const rrpb_graph_barrier *barrier,
                           char **error) {
    if(error)*error=NULL;
    if(!r || (!nodes && count) || count>4096 || !barrier ||
       !barrier->suspend || !barrier->resume) {
        if(error)*error=g_strdup("Invalid generator graph handoff arguments");
        return -1;
    }
    if(!count)return 0;
    prepared *p=g_new0(prepared,count);
    const char *failure="Generator handoff refused";
    uint8_t *data=NULL;
    bool suspended=false;
    size_t changes=0;
    for(size_t i=0;i<count;i++){
        rrpb_live_generator *n=&nodes[i];
        if(!n->type_id && !n->instance && !n->lease)continue;
        if(!n->type_id || !n->instance || !n->lease ||
           !n->rate || !n->channels || n->channels>2){
            failure="Invalid live generator";goto failed;
        }
        rrpb_lease *candidate=rrpb_registry_acquire(r,n->type_id);
        if(!candidate){failure="Missing generator provider";goto failed;}
        const rrpb_module_descriptor *old=rrpb_lease_module(n->lease);
        const rrpb_module_descriptor *next=rrpb_lease_module(candidate);
        if(!strcmp(old->module_id,next->module_id) &&
           next->generation<=old->generation) {
            rrpb_lease_release(candidate);continue;
        }
        const rrpb_generator_api_v1 *before=rrpb_lease_generator(n->lease);
        const rrpb_generator_api_v1 *after=rrpb_lease_generator(candidate);
        if(strcmp(old->module_id,next->module_id) ||
           !before || !after || before->abi_version!=after->abi_version ||
           !before->supports(n->type_id) || !after->supports(n->type_id) ||
           rrpb_lease_block(n->lease)->schema_version!=
           rrpb_lease_block(candidate)->schema_version) {
            rrpb_lease_release(candidate);
            failure="Generator ownership, ABI or state schema changed";
            goto failed;
        }
        p[i].old_api=before;
        p[i].next_api=after;
        p[i].next=candidate;changes++;
    }
    if(!changes){cleanup(p,count);return 0;}
    if(!barrier->suspend(barrier->user)) {
        failure="Generator graph did not quiesce (TX or callback active)";
        goto failed;
    }
    suspended=true;
    data=g_try_malloc(RR_BLOCK_PLUGIN_MAX_STATE_BYTES);
    if(!data){failure="Generator state allocation failed";goto failed;}
    for(size_t i=0;i<count;i++){
        if(!p[i].next)continue;
        rrpb_live_generator *n=&nodes[i];
        rr_block_plugin_state_v1_t state={
            .bytes=data,.capacity=RR_BLOCK_PLUGIN_MAX_STATE_BYTES
        };
        if(!p[i].old_api->save_state(n->instance,&state) ||
           !state.format_version || !state.length ||
           state.length>state.capacity) {
            failure="Cannot serialize generator state";goto failed;
        }
        p[i].prepared=p[i].next_api->create(n->type_id,n->rate,
                                             n->channels,n->seed);
        if(!p[i].prepared ||
           !p[i].next_api->load_state(p[i].prepared,&state)) {
            failure="New generator rejected saved state";goto failed;
        }
    }
    for(size_t i=0;i<count;i++){
        if(!p[i].next)continue;
        rrpb_live_generator *n=&nodes[i];
        p[i].old_api->destroy(n->instance);
        rrpb_lease_release(n->lease);
        n->lease=p[i].next;
        n->instance=p[i].prepared;
        p[i].next=NULL;p[i].prepared=NULL;
    }
    g_free(data);
    cleanup(p,count);
    barrier->resume(barrier->user);
    return (int)changes;
failed:
    g_free(data);
    cleanup(p,count);
    if(suspended)barrier->resume(barrier->user);
    if(error)*error=g_strdup(failure);
    return -1;
}
