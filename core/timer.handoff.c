/* SPDX-License-Identifier: MIT */
#include <rrpb/handoff.h>
#include <glib.h>
#include <string.h>

/* Timer state is host-owned and pointer-free. A generation swap only changes
 * leased transition functions; graph wiring, deadline and fire count survive.
 * The host must serialize scheduler, script events and property callbacks. */
int rrpb_timer_handoff(rrpb_registry *registry,rrpb_live_timer *nodes,
                       size_t count,const rrpb_graph_barrier *barrier,
                       char **error) {
    if(error)*error=NULL;
    if(!registry || (!nodes && count) || count>4096 || !barrier ||
       !barrier->suspend || !barrier->resume) {
        if(error)*error=g_strdup("Invalid timer graph handoff arguments");
        return -1;
    }
    if(!count)return 0;
    rrpb_lease **staged=g_new0(rrpb_lease *,count);
    size_t changes=0;
    const char *failure="Timer handoff rejected";
    for(size_t i=0;i<count;i++) {
        rrpb_live_timer *n=&nodes[i];
        if(!n->lease && !n->type_id)continue;
        if(!n->lease || !n->type_id ||
           n->state.size!=sizeof(n->state) ||
           n->state.status>RRPB_TIMER_FIRED) {
            failure="Invalid live timer state";goto failed;
        }
        const rrpb_module_descriptor *old=rrpb_lease_module(n->lease);
        rrpb_lease *candidate=rrpb_registry_acquire(registry,n->type_id);
        if(!candidate) {failure="Missing timer provider";goto failed;}
        const rrpb_module_descriptor *next=rrpb_lease_module(candidate);
        if(!strcmp(old->module_id,next->module_id) &&
           next->generation<=old->generation) {
            rrpb_lease_release(candidate);
            continue;
        }
        const rrpb_timer_api_v1 *old_api=rrpb_lease_timer(n->lease);
        const rrpb_timer_api_v1 *new_api=rrpb_lease_timer(candidate);
        if(strcmp(old->module_id,next->module_id) ||
           !old_api || !new_api || !old_api->reset || !old_api->arm ||
           !old_api->tick || !new_api->reset || !new_api->arm || !new_api->tick ||
           old_api->abi_version!=new_api->abi_version ||
           rrpb_lease_block(n->lease)->schema_version !=
           rrpb_lease_block(candidate)->schema_version) {
            rrpb_lease_release(candidate);
            failure="Timer ABI, owner or saved-state schema changed";
            goto failed;
        }
        staged[i]=candidate;
        changes++;
    }
    if(!changes){g_free(staged);return 0;}
    if(!barrier->suspend(barrier->user)) {
        failure="Graph declined timer handoff during TX or scheduled callback";
        goto failed;
    }
    for(size_t i=0;i<count;i++) {
        if(!staged[i])continue;
        rrpb_lease *previous=nodes[i].lease;
        nodes[i].lease=staged[i];
        staged[i]=NULL;
        rrpb_lease_release(previous);
    }
    barrier->resume(barrier->user);
    g_free(staged);
    return (int)changes;
failed:
    for(size_t i=0;i<count;i++)rrpb_lease_release(staged[i]);
    g_free(staged);
    if(error)*error=g_strdup(failure);
    return -1;
}
