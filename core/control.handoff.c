/* SPDX-License-Identifier: MIT */
#include <rrpb/handoff.h>
#include <glib.h>
#include <string.h>
static const rrpb_control_class_v1 *class_for(
    const rrpb_control_api_v1 *api, const char *id) {
    if (!api || !id) return NULL;
    for (uint32_t i=0;i<api->class_count;i++)
        if (!strcmp(api->classes[i].type_id,id)) return &api->classes[i];
    return NULL;
}
static bool pins_match(const rrpb_control_class_v1 *a,
                       const rrpb_control_class_v1 *b) {
    if (!a || !b || a->input_count != b->input_count ||
        strcmp(a->output_port,b->output_port)) return false;
    for (uint32_t i=0;i<a->input_count;i++)
        if (strcmp(a->input_ports[i],b->input_ports[i])) return false;
    return true;
}
/* A candidate replaces an entire module generation, not merely the
 * representative class a host happened to lease. Validate ALL control
 * class IDs and ports, including NOT and dynamically sized gate families,
 * before any callback is suspended or old code is released. */
static bool schema_match(const rrpb_control_api_v1 *old,
                         const rrpb_control_api_v1 *next) {
    if (!old || !next || old->class_count != next->class_count)
        return false;
    for (uint32_t i=0; i<old->class_count; i++) {
        const rrpb_control_class_v1 *a=&old->classes[i];
        const rrpb_control_class_v1 *b=class_for(next,a->type_id);
        if (!pins_match(a,b)) return false;
    }
    return true;
}
int rrpb_control_handoff(rrpb_registry *registry,
                         rrpb_live_control *nodes, size_t count,
                         const rrpb_graph_barrier *barrier, char **error) {
    if(error)*error=NULL;
    if (!registry || (!nodes && count) || count>4096 || !barrier ||
        !barrier->suspend || !barrier->resume) {
        if(error)*error=g_strdup("Invalid control handoff arguments");
        return -1;
    }
    if(!count) return 0;
    rrpb_lease **staged=g_new0(rrpb_lease *,count);
    size_t changes=0;
    const char *failure="Control reload rejected";
    for(size_t i=0;i<count;i++) {
        rrpb_live_control *n=&nodes[i];
        if(!n->lease && !n->type_id) continue;
        if(!n->lease || !n->type_id) {
            failure="Invalid live control node"; goto failed;
        }
        const rrpb_module_descriptor *old=rrpb_lease_module(n->lease);
        rrpb_lease *candidate=rrpb_registry_acquire(registry,n->type_id);
        if(!candidate) { failure="Missing control provider";goto failed; }
        const rrpb_module_descriptor *next=rrpb_lease_module(candidate);
        if(!strcmp(old->module_id,next->module_id) &&
           next->generation<=old->generation) {
            rrpb_lease_release(candidate);
            continue;
        }
        if(strcmp(old->module_id,next->module_id) ||
           !schema_match(rrpb_lease_control(n->lease),
                         rrpb_lease_control(candidate)) ||
           !pins_match(class_for(rrpb_lease_control(n->lease),n->type_id),
                       class_for(rrpb_lease_control(candidate),n->type_id))) {
            rrpb_lease_release(candidate);
            failure="Control module owner or stable pin schema changed";
            goto failed;
        }
        staged[i]=candidate;
        changes++;
    }
    if(!changes) { g_free(staged); return 0; }
    if(!barrier->suspend(barrier->user)) {
        failure="Graph declined control handoff during PTT or active callback";
        goto failed;
    }
    /* No failure or allocator operation is permitted within the swap. */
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
