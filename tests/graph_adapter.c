/* SPDX-License-Identifier: GPL-2.0-only */
/* Optional two-SDK integration test: uses the actual loaded module, not
 * guessed or copied class metadata. No GTK/TUI requirements. */
#include <rrpb/rustyrig.graph.adapter.h>
#include <assert.h>
#include <string.h>
static bool suspend_graph(void *ctx) { (*(unsigned *)ctx)++; return true; }
static void resume_graph(void *ctx) { (*(unsigned *)ctx)++; }
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    rrpb_registry *registry=rrpb_registry_new(NULL);
    assert(registry);
    char *error=NULL;
    assert(rrpb_registry_load(registry,argv[1],&error));
    rrpb_lease *lease=rrpb_registry_acquire(registry,
                                           "rr-core:dsp/beep-buster");
    assert(lease);
    rr_audio_graph_t *graph=rr_audio_graph_new();
    assert(graph);
    assert(rr_audio_graph_add_node(graph,"beep.1",RR_AG_PROCESSOR));
    rrpb_live_block live={0};
    assert(rrpb_graph_live_block_create(registry,graph,"beep.1",
        "rr-core:dsp/beep-buster",48000,&live));
    assert(live.lease && live.instance);
    assert(rrpb_lease_graph_pins_match(graph,"beep.1",live.lease,48000));
    /* The graph owns the cable and resolved type, not the module DSO. */
    assert(rr_audio_graph_add_node(graph,"detect.sink",RR_AG_SINK));
    assert(rr_audio_graph_port_register(graph,"detect.sink",9,
                                        RR_SIGNAL_BOOL,FALSE,0,FALSE));
    guint64 preserved_wire=0;
    assert(rr_audio_graph_port_connect(graph,"beep.1",
        rrpb_pin_socket_id("output.detect"),"detect.sink",9,&preserved_wire));
    assert(preserved_wire);
    rr_audio_graph_snapshot_t snapshot={0};
    assert(rr_audio_graph_snapshot(graph,&snapshot));
    assert(snapshot.typed_port_count==6);
    assert(snapshot.typed_wire_count==1 &&
           snapshot.typed_wires[0].wire_id==preserved_wire &&
           snapshot.typed_wires[0].signal_type==RR_SIGNAL_BOOL);
    unsigned seen=0;
    for (unsigned i=0;i<snapshot.typed_port_count;i++) {
        const rr_ag_view_port_t *port=&snapshot.typed_ports[i];
        if (port->socket_id==rrpb_pin_socket_id("input.pcm")) {
            assert(port->signal_type==RR_SIGNAL_PCM && !port->output);
            assert(port->rate_hz==48000);
            seen++;
        }
        if (port->socket_id==rrpb_pin_socket_id("output.detect")) {
            assert(port->signal_type==RR_SIGNAL_BOOL && port->output);
            assert(port->role==RR_SIGNAL_ROLE_GENERIC);
            seen++;
        }
    }
    assert(seen==2);
    /* A second instance can never steal a previously published socket
     * inventory, and its failed creation does not replace the first. */
    rrpb_live_block duplicate={0};
    assert(!rrpb_graph_live_block_create(registry,graph,"beep.1",
        "rr-core:dsp/beep-buster",48000,&duplicate));
    assert(!duplicate.lease && !duplicate.instance);
    assert(rr_audio_graph_snapshot(graph,&snapshot));
    assert(snapshot.typed_port_count==6 && snapshot.typed_wire_count==1 &&
           snapshot.typed_wires[0].wire_id==preserved_wire);
    /* No newer generation: handoff must leave the graph and instance
     * unchanged, without unnecessarily entering the PTT barrier. */
    unsigned barrier_calls=0;
    rrpb_graph_barrier barrier={
       .suspend=suspend_graph,.resume=resume_graph,.user=&barrier_calls};
    rrpb_lease *initial=live.lease;
    void *initial_state=live.instance;
    assert(rrpb_graph_live_blocks_handoff(registry,graph,&live,1,
                                          &barrier,&error)==0);
    assert(live.lease==initial && live.instance==initial_state);
    assert(barrier_calls==0);
    assert(rr_audio_graph_snapshot(graph,&snapshot) &&
           snapshot.typed_wire_count==1 &&
           snapshot.typed_wires[0].wire_id==preserved_wire);
    /* Fail closed if a host attempts to reload an instance whose
     * actual socket inventory is missing from the graph. */
    rr_audio_graph_t *other=rr_audio_graph_new();
    assert(other && rr_audio_graph_add_node(other,"beep.1",RR_AG_PROCESSOR));
    assert(rrpb_graph_live_blocks_handoff(registry,other,&live,1,
                                          &barrier,&error)==-1);
    assert(error && strstr(error,"sockets differ"));
    g_free(error);error=NULL;
    assert(barrier_calls==0 && live.lease==initial);
    rr_audio_graph_free(other);
    rr_block_plugin_api_v1_t const *api=rrpb_lease_runtime(live.lease);
    assert(api && api->destroy);
    api->destroy(live.instance);
    rrpb_lease_release(live.lease);
    rr_audio_graph_free(graph);
    rrpb_lease_release(lease);
    rrpb_registry_free(registry);
    return 0;
}
