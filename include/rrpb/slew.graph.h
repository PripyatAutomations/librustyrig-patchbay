/* SPDX-License-Identifier: MIT */
#ifndef RRPB_SLEW_GRAPH_H
#define RRPB_SLEW_GRAPH_H
#include <rrpb/handoff.h>
/* Host-neutral scheduled slew nodes. Local and Remote own their typed wires,
 * persist node identities/properties and authorize any hardware sinks.
 * This adapter never invents a wire or silently bypasses a missing module.
 */
typedef struct rrpb_slew_graph rrpb_slew_graph;
typedef struct {
    char id[96];
    char input_source[96]; /* empty: disconnected, output stays invalid */
    rrpb_slew_config_v1 config;
    double output;
    bool valid, ramping;
} rrpb_slew_view;
/* Pull a validated CV sample from a source pin. false means missing, invalid
 * or source unreachable, not a valid zero. */
typedef bool (*rrpb_slew_read_fn)(const char *source,double *volts,void *user);
/* Push output validity and voltage on each tick, including invalidations.
 * The graph host, not this adapter, determines which consumers are connected. */
typedef void (*rrpb_slew_publish_fn)(const char *node,bool valid,
                                    double volts,bool ramping,void *user);
rrpb_slew_graph *rrpb_slew_graph_new(rrpb_registry *registry);
void rrpb_slew_graph_free(rrpb_slew_graph *graph);
bool rrpb_slew_graph_add(rrpb_slew_graph *graph,const char *id,
                         const rrpb_slew_config_v1 *config);
bool rrpb_slew_graph_remove(rrpb_slew_graph *graph,const char *id);
bool rrpb_slew_graph_connect(rrpb_slew_graph *graph,const char *id,
                             const char *source);
bool rrpb_slew_graph_property(rrpb_slew_graph *graph,const char *id,
                              const char *name,double value);
bool rrpb_slew_graph_get(const rrpb_slew_graph *graph,const char *id,
                         rrpb_slew_view *out);
size_t rrpb_slew_graph_count(const rrpb_slew_graph *graph);
/* Keyfile v1; stores only stable IDs, connected source and five properties.
 * Active output and timer state are never serialized. The importer validates
 * an entire replacement before swapping; a failure preserves the old graph.
 * Import is an owner-thread operation, not an audio callback. */
char *rrpb_slew_graph_export(const rrpb_slew_graph *graph);
bool rrpb_slew_graph_import(rrpb_slew_graph *graph,const char *serialized);

/* A host invokes this on its serialized monotonic control scheduler.
 * Graph ticks MUST continue while a ramp is in progress, even if the input
 * value stays unchanged. Changes to wires/properties and ticks are serialized.
 * Return false on host/module failure, after publishing invalid outputs. */
bool rrpb_slew_graph_tick(rrpb_slew_graph *graph,int64_t monotonic_ms,
                          rrpb_slew_read_fn read,rrpb_slew_publish_fn publish,
                          void *user);
/* Reacquire available newer module generations with quiescent host lock.
 * All instances preserve numeric state and stable pins on successful swap. */
int rrpb_slew_graph_reload(rrpb_slew_graph *graph,
                           const rrpb_graph_barrier *barrier,char **error);
#endif
