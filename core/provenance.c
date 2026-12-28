/* SPDX-License-Identifier: MIT */
#include <rrpb/provenance.h>
#include <string.h>
#define RRPB_PROVENANCE_STACK 4096u
static bool valid(rrpb_provenance_endpoint e) {
    return e.node && *e.node && e.port && *e.port;
}
static bool same(rrpb_provenance_endpoint a, rrpb_provenance_endpoint b) {
    return !strcmp(a.node,b.node) && !strcmp(a.port,b.port);
}
typedef struct { rrpb_provenance_endpoint e; size_t next_edge; bool entered, matched_origin, incoming; } frame;
rrpb_provenance_result rrpb_provenance_trace(
    const rrpb_provenance_edge *edges, size_t edge_count,
    const rrpb_provenance_origin *origins, size_t origin_count,
    rrpb_provenance_endpoint destination, size_t max_visits) {
    rrpb_provenance_result r={0};
    if (!valid(destination) || (edge_count && !edges) ||
        (origin_count && !origins)) { r.status=RRPB_PROVENANCE_INVALID;return r; }
    const size_t cap = !max_visits || max_visits>RRPB_PROVENANCE_STACK ?
        RRPB_PROVENANCE_STACK : max_visits;
    frame stack[RRPB_PROVENANCE_STACK];
    size_t depth=1;
    stack[0]=(frame){.e=destination};
    const char *chosen=NULL;
    uint64_t hz=0;
    bool cycle=false, conflicting_hz=false;
    while(depth) {
        frame *f=&stack[depth-1];
        if(!f->entered) {
            if(++r.visited>cap) {r.status=RRPB_PROVENANCE_LIMIT;return r;}
            f->entered=true;
            for(size_t i=0;i<origin_count;i++) {
                if(!valid(origins[i].output) || !origins[i].vfo_id ||
                   !*origins[i].vfo_id || !same(f->e,origins[i].output))continue;
                f->matched_origin=true;
                ++r.origins_found;
                if(chosen && strcmp(chosen,origins[i].vfo_id)) {
                    r.status=RRPB_PROVENANCE_AMBIGUOUS;return r;
                }
                chosen=origins[i].vfo_id;
                if(origins[i].dial_hz) {
                    if(hz && hz!=origins[i].dial_hz)conflicting_hz=true;
                    else hz=origins[i].dial_hz;
                }
            }
        }
        bool descended=false;
        while(f->next_edge<edge_count) {
            const rrpb_provenance_edge *edge=&edges[f->next_edge++];
            if(!valid(edge->source) || !valid(edge->target) ||
               !same(edge->target,f->e)) continue;
            f->incoming=true;
            bool loop=false;
            for(size_t j=0;j<depth;j++)
                if(same(stack[j].e,edge->source)) {loop=true;break;}
            if(loop) {cycle=true;continue;}
            if(depth>=cap) {r.status=RRPB_PROVENANCE_LIMIT;return r;}
            stack[depth++]=(frame){.e=edge->source};
            descended=true;
            break;
        }
        if(!descended) {
            if(!f->incoming && !f->matched_origin)++r.unresolved_leaves;
            --depth;
        }
    }
    if(cycle){r.status=RRPB_PROVENANCE_CYCLE;return r;}
    if(r.unresolved_leaves){r.status=RRPB_PROVENANCE_UNRESOLVED;return r;}
    if(!chosen)return r;
    r.status=RRPB_PROVENANCE_UNIQUE;
    r.vfo_id=chosen;
    r.dial_hz=conflicting_hz?0:hz;
    return r;
}
