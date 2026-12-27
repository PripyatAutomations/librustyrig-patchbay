/* SPDX-License-Identifier: MIT */
#include <rrpb/handoff.h>
#include <glib.h>
#include <string.h>
#include <stdio.h>

typedef struct { unsigned stopped, started; bool permit; bool paused; } test_graph;
static bool suspend_graph(void *arg) {
    test_graph *g = arg;
    g->stopped++;
    if (!g->permit) return false; /* e.g. TX/PTT still active */
    g_assert_false(g->paused);
    g->paused = true;
    return true;
}
static void resume_graph(void *arg) {
    test_graph *g = arg;
    g_assert_true(g->paused);
    g->paused = false;
    g->started++;
}
int main(int argc, char **argv) {
    g_assert_cmpint(argc, ==, 3);
    rrpb_registry *registry = rrpb_registry_new(NULL);
    char *error = NULL;
    g_assert_true(rrpb_registry_load(registry, argv[1], &error));
    rrpb_live_block blocks[2] = {0};
    const char *classes[] = {"rr-core:audio/squelch","rr-core:audio/cng"};
    const char *ids[] = {"test.squelch","test.cng"};
    for (unsigned i = 0; i < 2; i++) {
        blocks[i].type_id = classes[i];
        blocks[i].config = (rr_block_plugin_instance_v1_t){ids[i], 16000, 1};
        blocks[i].lease = rrpb_registry_acquire(registry, classes[i]);
        g_assert_nonnull(blocks[i].lease);
        const rr_block_plugin_api_v1_t *api = rrpb_lease_runtime(blocks[i].lease);
        g_assert_nonnull(api);
        blocks[i].instance = api->create(classes[i], &blocks[i].config);
        g_assert_nonnull(blocks[i].instance);
    }
    g_assert_true(rrpb_registry_load(registry, argv[2], &error));
    test_graph graph = {.permit = false};
    const rrpb_graph_barrier barrier = {suspend_graph,resume_graph,&graph};
    void *before[2] = {blocks[0].instance, blocks[1].instance};
    g_assert_cmpint(rrpb_registry_handoff(registry, blocks, 2, &barrier,
                                          &error), ==, -1);
    g_assert_nonnull(error);
    g_clear_pointer(&error, g_free);
    g_assert_false(graph.paused);
    g_assert_cmpuint(graph.stopped, ==, 1);
    g_assert_cmpuint(graph.started, ==, 0);
    g_assert_true(blocks[0].instance == before[0]);
    g_assert_true(blocks[1].instance == before[1]);

    /* Force a late create/restore failure AFTER the graph is suspended and
     * the first instance has already been staged. Nothing may be published.
     * The provider only creates 16/44.1/48 kHz instances.
     */
    graph.permit = true;
    blocks[1].config.rate = 32000;
    g_assert_cmpint(rrpb_registry_handoff(registry, blocks, 2, &barrier,
                                          &error), ==, -1);
    g_assert_nonnull(error);
    g_clear_pointer(&error, g_free);
    g_assert_false(graph.paused);
    g_assert_true(blocks[0].instance == before[0]);
    g_assert_true(blocks[1].instance == before[1]);
    g_assert_cmpuint(graph.stopped, ==, 2);
    g_assert_cmpuint(graph.started, ==, 1);
    blocks[1].config.rate = 16000;

    g_assert_cmpint(rrpb_registry_handoff(registry, blocks, 2, &barrier,
                                          &error), ==, 2);
    g_assert_null(error);
    g_assert_cmpuint(graph.stopped, ==, 3);
    g_assert_cmpuint(graph.started, ==, 2);
    g_assert_false(graph.paused);
    for (unsigned i = 0; i < 2; i++) {
        g_assert_true(blocks[i].instance != before[i]);
        const rrpb_module_descriptor *m = rrpb_lease_module(blocks[i].lease);
        g_assert_true(m->generation > 0);
        const rr_block_plugin_api_v1_t *api = rrpb_lease_runtime(blocks[i].lease);
        float in[320] = {0}, out[320] = {0};
        g_assert_true(api->process(blocks[i].instance, in, out, 320, 0.5f));
    }
    /* Repeated scans/reload requests are a no-op without suspending. */
    g_assert_cmpint(rrpb_registry_handoff(registry, blocks, 2, &barrier,
                                          &error), ==, 0);
    g_assert_cmpuint(graph.stopped, ==, 3);
    for (unsigned i = 0; i < 2; i++) {
        rrpb_lease_runtime(blocks[i].lease)->destroy(blocks[i].instance);
        rrpb_lease_release(blocks[i].lease);
    }
    /* Only collect while callbacks are drained, never during active DSP. */
    g_assert_true(suspend_graph(&graph));
    g_assert_cmpuint(rrpb_registry_collect(registry), ==, 1);
    resume_graph(&graph);
    rrpb_registry_free(registry);
    puts("PASS: suspended 2-instance hot handoff, TX refusal, retirement");
    return 0;
}
