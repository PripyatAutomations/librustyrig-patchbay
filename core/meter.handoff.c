/* SPDX-License-Identifier: MIT */
#include <rrpb/handoff.h>
#include <glib.h>
#include <string.h>

/* Stateless meters retain no module-owned data. Their graph-owned snapshot,
 * L/R source, presentation and wiring are untouched during a lease swap. */
int rrpb_meter_handoff(rrpb_registry *r,rrpb_live_meter *nodes,size_t count,
                       const rrpb_graph_barrier *barrier,char **error) {
    if(error)*error=NULL;
    if(!r || (!nodes && count) || count>4096 || !barrier ||
       !barrier->suspend || !barrier->resume) {
        if(error)*error=g_strdup("Invalid meter handoff arguments");
        return -1;
    }
    if(!count)return 0;
    rrpb_lease **staged=g_new0(rrpb_lease *,count);
    size_t changes=0;
    const char *failure="Meter handoff rejected";
    for(size_t i=0;i<count;i++) {
        rrpb_live_meter *n=&nodes[i];
        if(!n->lease && !n->type_id)continue;
        if(!n->lease || !n->type_id) {
            failure="Invalid live meter";goto failed;
        }
        rrpb_lease *candidate=rrpb_registry_acquire(r,n->type_id);
        if(!candidate){failure="Missing meter provider";goto failed;}
        const rrpb_module_descriptor *a=rrpb_lease_module(n->lease);
        const rrpb_module_descriptor *b=rrpb_lease_module(candidate);
        if(!strcmp(a->module_id,b->module_id) &&
           b->generation<=a->generation) {
            rrpb_lease_release(candidate);
            continue;
        }
        const rrpb_meter_api_v1 *old=rrpb_lease_meter(n->lease);
        const rrpb_meter_api_v1 *next=rrpb_lease_meter(candidate);
        if(strcmp(a->module_id,b->module_id) || !old || !next ||
           old->abi_version!=next->abi_version ||
           !next->cv || !next->pcm || !next->pcm_s16 ||
           rrpb_lease_block(n->lease)->schema_version!=
           rrpb_lease_block(candidate)->schema_version) {
            rrpb_lease_release(candidate);
            failure="Meter ABI, owner or saved schema changed";
            goto failed;
        }
        staged[i]=candidate;
        changes++;
    }
    if(!changes){g_free(staged);return 0;}
    if(!barrier->suspend(barrier->user)) {
        failure="Graph declined meter handoff during TX or active callback";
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
