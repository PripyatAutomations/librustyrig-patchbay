/* SPDX-License-Identifier: GPL-2.0-only */
/* Optional two-SDK integration test: uses the actual loaded module, not
 * guessed or copied class metadata. No GTK/TUI requirements. */
#include <rrpb/rustyrig.graph.adapter.h>
#include <assert.h>
#include <string.h>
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
    assert(rrpb_register_lease_graph_pins(graph,"beep.1",lease,48000));
    rr_audio_graph_snapshot_t snapshot={0};
    assert(rr_audio_graph_snapshot(graph,&snapshot));
    assert(snapshot.typed_port_count==5);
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
    /* A second generation cannot silently rebind existing socket IDs.
     * The failed transaction leaves the entire graph intact. */
    assert(!rrpb_register_lease_graph_pins(graph,"beep.1",lease,48000));
    assert(rr_audio_graph_snapshot(graph,&snapshot));
    assert(snapshot.typed_port_count==5 && snapshot.typed_wire_count==0);
    rr_audio_graph_free(graph);
    rrpb_lease_release(lease);
    rrpb_registry_free(registry);
    return 0;
}
