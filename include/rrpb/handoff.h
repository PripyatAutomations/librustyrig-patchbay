/* SPDX-License-Identifier: MIT */
#ifndef RRPB_HANDOFF_H
#define RRPB_HANDOFF_H
#include <rrpb/loader.h>

/* Owned by the graph. The loader never changes stable IDs, pins or wires.
 * No audio callback, script event or property write may access these fields
 * while the host's quiescence barrier is held.
 */
typedef struct {
    const char *type_id;
    rr_block_plugin_instance_v1_t config;
    rrpb_lease *lease;  /* Pins the implementation */
    void *instance;     /* Created by rrpb_lease_runtime(lease)->create */
} rrpb_live_block;

/* Both callbacks are mandatory. suspend MUST wait until all graph DSP,
 * script/event and property callbacks have drained, and MUST establish the
 * host's safe PTT policy before returning true. A host may decline reload
 * while TX is active instead of interrupting the transmission.
 *
 * Resume is called exactly once after each successful suspend, on success
 * or rollback. Never call these callbacks from the PCM processing thread.
 */
typedef struct {
    bool (*suspend)(void *user);
    void (*resume)(void *user);
    void *user;
} rrpb_graph_barrier;

/* New module generations must be loaded/scanned before invoking handoff.
 * Returns count of replaced instances; 0 means no newer runtime available.
 * On failure returns -1 and stores a g_malloc allocated diagnostic in *error.
 * This is an all-or-nothing update, not a per-block best effort.
 * Ownership of all blocks remains with the graph.
 *
 * A graph must supply the full set of instances that need migrating for any
 * involved module generation, not an arbitrary subset of those instances.
 */
int rrpb_registry_handoff(rrpb_registry *registry, rrpb_live_block *blocks,
                          size_t count, const rrpb_graph_barrier *barrier,
                          char **error);
#endif
