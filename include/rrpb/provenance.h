/* SPDX-License-Identifier: MIT */
#ifndef RRPB_PROVENANCE_H
#define RRPB_PROVENANCE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Runtime-neutral upstream lineage. Hosts publish a snapshot of executable
 * links: ordinary wires, internal block input->output dependencies, trunk
 * pairs and IC interfaces. No GTK, backend SDK or hardware operation.
 *
 * IDs are persistent graph endpoint identities, not display labels. Exactly
 * one producer is required for an unambiguous VFO. An inline processor
 * publishes a directed input->output dependency, while a mixer publishes
 * all active inputs. A selector publishes ONLY its selected active input.
 */
typedef struct {
    const char *node;
    const char *port;
} rrpb_provenance_endpoint;
typedef struct {
    rrpb_provenance_endpoint source, target;
} rrpb_provenance_edge;
typedef struct {
    rrpb_provenance_endpoint output;
    const char *vfo_id;       /* stable identity of observed VFO */
    uint64_t dial_hz;        /* 0 means frequency unknown */
} rrpb_provenance_origin;
typedef enum {
    RRPB_PROVENANCE_NONE = 0,
    RRPB_PROVENANCE_UNIQUE,
    RRPB_PROVENANCE_AMBIGUOUS,
    RRPB_PROVENANCE_CYCLE,
    RRPB_PROVENANCE_UNRESOLVED, /* one or more upstream boundaries have no known origin */
    RRPB_PROVENANCE_LIMIT,
    RRPB_PROVENANCE_INVALID
} rrpb_provenance_status;
typedef struct {
    rrpb_provenance_status status;
    const char *vfo_id;       /* borrowed from origins; only when UNIQUE */
    uint64_t dial_hz;        /* zero if not known or conflicting */
    size_t origins_found;
    size_t visited;
    size_t unresolved_leaves;
} rrpb_provenance_result;
/* Pure, bounded query. No malloc and no graph mutation; caller's snapshot
 * must stay immutable during the query. max_visits 0 uses 4096.
 * Only roots reachable through directed edges count. A cycle, excess
 * capacity, or unknown origin never yields a guessed frequency.
 */
rrpb_provenance_result rrpb_provenance_trace(
    const rrpb_provenance_edge *edges, size_t edge_count,
    const rrpb_provenance_origin *origins, size_t origin_count,
    rrpb_provenance_endpoint destination, size_t max_visits);
#ifdef __cplusplus
}
#endif
#endif
