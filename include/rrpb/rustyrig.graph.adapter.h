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
#include <rrpb/loader.h>
#include <librustyrig/audio.graph.h>
#include <librustyrig/block.registry.h>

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
        if (type==RR_SIGNAL_ANY ||
            (pcm_rate_hz && type!=RR_SIGNAL_PCM &&
             p->accepted_types==RR_SIGNAL_TYPE_BIT(RR_SIGNAL_PCM)))
            return false;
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
#endif
