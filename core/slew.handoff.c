/* SPDX-License-Identifier: MIT */
#include <rrpb/handoff.h>
#include <glib.h>
#include <string.h>
/* The host retains history and settings. A newer provider generation must
 * expose identical persisted pins and ABI before a quiesced swap. */
int rrpb_slew_handoff(rrpb_registry *registry,rrpb_live_slew *nodes,
                      size_t count,const rrpb_graph_barrier *barrier,
                      char **error) {
    if(error)*error=NULL;
    if(!registry || (!nodes && count) || count>4096 || !barrier ||
       !barrier->suspend || !barrier->resume) {
        if(error)*error=g_strdup("Invalid slew graph handoff arguments");
        return -1;
    }
    if(!count)return 0;
    rrpb_lease **staged=g_new0(rrpb_lease *,count);
    size_t changes=0;
    const char *failure="Slew handoff rejected";
    for(size_t i=0;i<count;i++) {
        rrpb_live_slew *n=&nodes[i];
        if(!n->lease && !n->type_id)continue;
        if(!n->lease || !n->type_id ||
           n->state.size!=sizeof(n->state)) {
            failure="Invalid live slew state";goto failed;
        }
        rrpb_lease *candidate=rrpb_registry_acquire(registry,n->type_id);
        if(!candidate){failure="Missing slew provider";goto failed;}
        const rrpb_module_descriptor *old=rrpb_lease_module(n->lease);
        const rrpb_module_descriptor *next=rrpb_lease_module(candidate);
        if(!strcmp(old->module_id,next->module_id) &&
           next->generation<=old->generation) {
            rrpb_lease_release(candidate);
            continue;
        }
        const rrpb_slew_api_v1 *a=rrpb_lease_slew(n->lease);
        const rrpb_slew_api_v1 *b=rrpb_lease_slew(candidate);
        if(strcmp(old->module_id,next->module_id) ||
           !a || !b || a->abi_version!=b->abi_version ||
           strcmp(a->input_port,b->input_port) ||
           strcmp(a->output_port,b->output_port) ||
           strcmp(a->type_id,b->type_id) ||
           rrpb_lease_block(n->lease)->schema_version!=
           rrpb_lease_block(candidate)->schema_version) {
            rrpb_lease_release(candidate);
            failure="Slew ABI, owner or stable pin schema changed";goto failed;
        }
        staged[i]=candidate;
        changes++;
    }
    if(!changes){g_free(staged);return 0;}
    if(!barrier->suspend(barrier->user)) {
        failure="Graph declined slew handoff during TX or active callback";
        goto failed;
    }
    for(size_t i=0;i<count;i++) {
        if(!staged[i])continue;
        rrpb_lease *previous=nodes[i].lease;
        nodes[i].lease=staged[i];staged[i]=NULL;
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
