/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef RRPB_RUSTYRIG_GRAPH_ADAPTER_H
#define RRPB_RUSTYRIG_GRAPH_ADAPTER_H
/* Optional host bridge: include only in clients that use BOTH SDKs.
 * Neither rrpb-core nor its loadable module ABI depends on librustyrig.
 * GTK, TUI and server use this same headless conversion.
 *
 * Caller must retain the lease while inspecting its borrowed pin symbols.
 * The destination graph copies type/role/socket metadata in one atomic
 * transaction; execution, hot reload and TX/PTT authorization remain
 * the host's responsibility. Do not call while DSP workers are running. */
#include <rrpb/handoff.h>
#include <librustyrig/audio.graph.h>
#include <librustyrig/block.registry.h>
#include <glib.h>
#include <string.h>

static inline bool rrpb_register_lease_graph_pins(
    rr_audio_graph_t *graph, const char *instance,
    const rrpb_lease *lease, uint32_t pcm_rate_hz) {
    const size_t count=rrpb_lease_pins(lease,NULL,0);
    if (!graph || !instance || !*instance || !count ||
        count>RR_AUDIO_GRAPH_MAX_TYPED_PORTS_PER_NODE)
        return false;
    rrpb_pin_info info[RR_AUDIO_GRAPH_MAX_TYPED_PORTS_PER_NODE]={0};
    rr_block_pin_descriptor_t pins[RR_AUDIO_GRAPH_MAX_TYPED_PORTS_PER_NODE]={0};
    if (rrpb_lease_pins(lease,info,count)!=count)
        return false;
    for (size_t i=0;i<count;i++) {
        const rrpb_pin_info *p=&info[i];
        if (!p->id || !*p->id || !p->socket_id || p->channels!=1 ||
            p->role!=RR_SIGNAL_ROLE_GENERIC ||
            !p->accepted_types ||
            (p->accepted_types & (p->accepted_types-1u)))
            return false; /* v1 modules declare one concrete type only. */
        rr_signal_type_t type=RR_SIGNAL_ANY;
        for (unsigned k=RR_SIGNAL_BOOL;k<=RR_SIGNAL_REAL;k++)
            if (p->accepted_types==RR_SIGNAL_TYPE_BIT(k)) {
                type=(rr_signal_type_t)k;
                break;
            }
        if (type==RR_SIGNAL_ANY) return false;
        pins[i]=(rr_block_pin_descriptor_t){
            .socket_id=p->socket_id,
            .contract={
                .port={.id=p->id,
                    .pin={type,RR_SIGNAL_ROLE_GENERIC},
                    .direction=p->output?RR_SIGNAL_OUTPUT:RR_SIGNAL_INPUT}},
            .label=p->id,
            .rate_hz=type==RR_SIGNAL_PCM?pcm_rate_hz:0,
            .allow_mix=false
        };
    }
    return rr_audio_graph_port_register_batch(graph,instance,pins,count);
}

/* Read-only contract check for an already-published instance. The graph
 * snapshot is owned by the host, not by the DSO generation. A matching
 * type mask, role, direction, clock, and stable socket ID is mandatory.
 * This intentionally rejects additions/deletions during live replacement:
 * a future graph schema migration must coordinate its own wire transaction. */
static inline bool rrpb_lease_graph_pins_match(
    const rr_audio_graph_t *graph,const char *node,
    const rrpb_lease *lease,uint32_t pcm_rate_hz) {
    if (!graph || !node || !lease) return false;
    const size_t count=rrpb_lease_pins(lease,NULL,0);
    if (!count || count>RR_AUDIO_GRAPH_MAX_TYPED_PORTS_PER_NODE)
        return false;
    rrpb_pin_info pins[RR_AUDIO_GRAPH_MAX_TYPED_PORTS_PER_NODE]={0};
    if(rrpb_lease_pins(lease,pins,count)!=count)return false;
    /* A snapshot is a value copy: no pointers back into loaded modules. */
    rr_audio_graph_snapshot_t snapshot={0};
    if(!rr_audio_graph_snapshot(graph,&snapshot))return false;
    unsigned node_index=snapshot.node_count;
    for(unsigned i=0;i<snapshot.node_count;i++)
        if(!strcmp(snapshot.nodes[i].id,node)){node_index=i;break;}
    if(node_index==snapshot.node_count)return false;
    size_t actual=0;
    for(unsigned i=0;i<snapshot.typed_port_count;i++)
        if(snapshot.typed_ports[i].node==node_index)actual++;
    if(actual!=count)return false;
    for(size_t k=0;k<count;k++) {
        const rrpb_pin_info *p=&pins[k];
        if(!p->id || !p->socket_id || p->channels!=1 ||
           p->role!=RR_SIGNAL_ROLE_GENERIC || !p->accepted_types ||
           (p->accepted_types & (p->accepted_types-1u)))
           return false;
        unsigned matches=0;
        for(unsigned j=0;j<snapshot.typed_port_count;j++) {
            const rr_ag_view_port_t *port=&snapshot.typed_ports[j];
            if(port->node!=node_index || port->socket_id!=p->socket_id)
                continue;
            matches++;
            if(port->output!=p->output ||
               port->role!=RR_SIGNAL_ROLE_GENERIC ||
               port->accepted_types!=0 ||
               port->signal_type>=32u ||
               p->accepted_types!=RR_SIGNAL_TYPE_BIT(port->signal_type) ||
               port->rate_hz!=(port->signal_type==RR_SIGNAL_PCM ?
                              pcm_rate_hz : 0))
                return false;
        }
        if(matches!=1)return false;
    }
    return true;
}

/* Creation publishes nothing unless BOTH the executable instance and
 * complete graph pin registration succeed. The host must have added the
 * graph node and must serialize against graph edits/callbacks.
 * No callback runs here and this never implies permission to transmit. */
static inline bool rrpb_graph_live_block_create(
    rrpb_registry *registry,rr_audio_graph_t *graph,const char *node,
    const char *type_id,uint32_t rate_hz,rrpb_live_block *out) {
    if(!registry || !graph || !node || !*node ||
       !type_id || !*type_id || !out || out->lease || out->instance)
        return false;
    rrpb_lease *lease=rrpb_registry_acquire(registry,type_id);
    const rr_block_plugin_api_v1_t *api=rrpb_lease_runtime(lease);
    if(!api || !api->create || !api->destroy) {
        rrpb_lease_release(lease);
        return false;
    }
    const rr_block_plugin_instance_v1_t config={node,rate_hz,1};
    void *instance=api->create(type_id,&config);
    if(!instance) {
        rrpb_lease_release(lease);
        return false;
    }
    if(!rrpb_register_lease_graph_pins(graph,node,lease,rate_hz)) {
        api->destroy(instance);
        rrpb_lease_release(lease);
        return false;
    }
    *out=(rrpb_live_block){
        .type_id=type_id,.config=config,.lease=lease,.instance=instance};
    return true;
}

/* Hot reload preflights ALL instances before asking the existing shared
 * handoff machinery to quiesce graph + PTT, save/restore state and commit.
 * Call with the complete host-owned set of module instances, not a subset.
 * The graph and its socket/wire IDs are unchanged by this wrapper.
 * Schema-changing generations fail closed; graph migrations are separate. */
static inline int rrpb_graph_live_blocks_handoff(
    rrpb_registry *registry,const rr_audio_graph_t *graph,
    rrpb_live_block *blocks,size_t count,
    const rrpb_graph_barrier *barrier,char **error) {
    if(error)*error=NULL;
    if(!registry || !graph || (!blocks && count) || !barrier ||
       !barrier->suspend || !barrier->resume) {
        if(error)*error=g_strdup("Invalid graph-aware handoff arguments");
        return -1;
    }
    for(size_t i=0;i<count;i++) {
        rrpb_live_block *live=&blocks[i];
        if(!live->lease && !live->instance && !live->type_id)continue;
        if(!live->lease || !live->instance || !live->type_id ||
           !live->config.instance_id ||
           !rrpb_lease_graph_pins_match(graph,live->config.instance_id,
                                        live->lease,live->config.rate)) {
            if(error)*error=g_strdup("Live module sockets differ from graph");
            return -1;
        }
        rrpb_lease *candidate=rrpb_registry_acquire(registry,live->type_id);
        bool match=candidate && rrpb_lease_graph_pins_match(
            graph,live->config.instance_id,candidate,live->config.rate);
        rrpb_lease_release(candidate);
        if(!match) {
            if(error)*error=g_strdup("Replacement module sockets differ from graph");
            return -1;
        }
    }
    return rrpb_registry_handoff(registry,blocks,count,barrier,error);
}
#endif
