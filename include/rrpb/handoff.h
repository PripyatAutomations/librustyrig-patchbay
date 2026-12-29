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

/* Multiport PCM blocks have a different callback ABI from v1 single-PCM
 * processors. Never cast one into rrpb_live_block; use this separately
 * validated transaction. The host retains graph IDs, pins and wiring. */
typedef struct {
    const char *type_id;
    rr_block_plugin_instance_v1_t config;
    rrpb_lease *lease;
    void *instance;
} rrpb_live_multiport;
int rrpb_multiport_handoff(rrpb_registry *registry,
                           rrpb_live_multiport *blocks,size_t count,
                           const rrpb_graph_barrier *barrier,char **error);

/* Stateless CV/control blocks (logic gates and A/B selectors) have no DSP
 * history, but still need an atomic generation handoff: old function
 * pointers cannot be invalidated while a graph callback evaluates them.
 * All nodes passed here must be owned by the same graph barrier. */
typedef struct {
    const char *type_id;
    rrpb_lease *lease;
} rrpb_live_control;

/* Returns swapped nodes, 0 if unchanged, -1 on validation or barrier
 * failure. Neither pins nor connections are mutated. The host must
 * defer reload while PTT is active and stop graph control callbacks in
 * suspend(), then restart them in resume().
 */
int rrpb_control_handoff(rrpb_registry *registry,
                         rrpb_live_control *nodes, size_t count,
                         const rrpb_graph_barrier *barrier, char **error);
/* Portable timer handoff: the live schedule, wall/monotonic clock domain,
 * count and graph identity remain owned by the client/server/TUI. */
typedef struct {
    const char *type_id;
    rrpb_lease *lease;
    rrpb_timer_state_v1 state;
} rrpb_live_timer;
int rrpb_timer_handoff(rrpb_registry *registry, rrpb_live_timer *nodes,
                       size_t count, const rrpb_graph_barrier *barrier,
                       char **error);
/* Slew state and configuration are graph-owned, never serialized as active
 * hardware permissions. A quiescence barrier preserves a running ramp. */
typedef struct {
    const char *type_id;
    rrpb_lease *lease;
    rrpb_slew_state_v1 state;
    rrpb_slew_config_v1 config;
} rrpb_live_slew;
int rrpb_slew_handoff(rrpb_registry *registry,rrpb_live_slew *nodes,
                      size_t count,const rrpb_graph_barrier *barrier,
                      char **error);
/* Stateless measurement provider. A graph owner holds exactly one lease
 * per live meter (or shares a pinned lease if callbacks are serialized).
 * Preserve graph-owned measurement snapshots, source subscriptions and UI. */
typedef struct {
    const char *type_id;
    rrpb_lease *lease;
} rrpb_live_meter;
int rrpb_meter_handoff(rrpb_registry *registry, rrpb_live_meter *nodes,
                       size_t count, const rrpb_graph_barrier *barrier,
                       char **error);
/* Generator identity and PCM connections stay host-owned. The generator
 * instance and its frequency/phase/noise history move between generations
 * under the same graph/PTT barrier used by DSP and multiport modules. */
typedef struct {
    const char *type_id;
    uint32_t rate,channels,seed;
    rrpb_lease *lease;
    void *instance;
} rrpb_live_generator;
int rrpb_generator_handoff(rrpb_registry *registry,
                           rrpb_live_generator *nodes,size_t count,
                           const rrpb_graph_barrier *barrier,char **error);
#endif
