/* SPDX-License-Identifier: MIT */
#include <rrpb/loader.h>
#include <glib.h>
#include <stdio.h>
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    char *path = g_canonicalize_filename(argv[1], NULL);
    rrpb_registry *r = rrpb_registry_new(NULL);
    unsigned rejected = 0;
    g_assert_nonnull(r);
    /* Twelve module families plus the native PCM engine. */
    g_assert_cmpuint(rrpb_registry_scan(r, path, &rejected), ==, 13);
    g_assert_cmpuint(rejected, ==, 0);
    for (unsigned i = 0; i < 2; i++) {
        rrpb_lease *a = rrpb_registry_acquire(r, "rr-core:audio/squelch");
        rrpb_lease *d = rrpb_registry_acquire(r, "rr-core:dsp/beep-buster");
        rrpb_lease *l = rrpb_registry_acquire(r, "gate:AND");
        rrpb_lease *sw = rrpb_registry_acquire(r, "switch:ab");
        rrpb_lease *t = rrpb_registry_acquire(r, "timer:solar");
        rrpb_lease *meter = rrpb_registry_acquire(r, "meter:voltage");
        rrpb_lease *generator = rrpb_registry_acquire(r,"rr-core:generator/sine");
        rrpb_lease *f = rrpb_registry_acquire(r, "rr-core:filter/low-pass");
        rrpb_lease *tone = rrpb_registry_acquire(r, "rr-core:dsp/tone-detector");
        rrpb_lease *output_sw = rrpb_registry_acquire(r, "rr-core:audio/output-switch-1x8");
        rrpb_lease *input_sw = rrpb_registry_acquire(r, "rr-core:audio/input-switch-8x1");
        rrpb_lease *engine = rrpb_registry_acquire(r, "rr-core:audio/mixer.mono");
        g_assert_nonnull(engine);
        g_assert_nonnull(rrpb_lease_engine(engine));
        g_assert_true((rrpb_lease_capabilities(engine) & RRPB_CAP_ENGINE) != 0);
        rrpb_lease_release(engine);
        g_assert_nonnull(a);
        g_assert_nonnull(d);
        g_assert_nonnull(l);
        g_assert_nonnull(sw);
        g_assert_nonnull(t);
        g_assert_nonnull(meter);
        g_assert_nonnull(rrpb_lease_meter(meter));
        g_assert_nonnull(generator);
        g_assert_nonnull(rrpb_lease_generator(generator));
        g_assert_true((rrpb_lease_capabilities(generator) & RRPB_CAP_GENERATOR) != 0);
        g_assert_true((rrpb_lease_capabilities(meter) & RRPB_CAP_METER) != 0);
        g_assert_true((rrpb_lease_capabilities(t) & RRPB_CAP_TIMER) != 0);
        g_assert_true((rrpb_lease_capabilities(l) & RRPB_CAP_CONTROL) != 0);
        g_assert_true((rrpb_lease_capabilities(output_sw) & RRPB_CAP_MULTIPORT) != 0);
        g_assert_true((rrpb_lease_capabilities(a) & RRPB_CAP_PROCESSOR) != 0);
        g_assert_nonnull(f);
        g_assert_nonnull(tone);
        g_assert_nonnull(output_sw);
        g_assert_nonnull(input_sw);
        g_assert_nonnull(rrpb_lease_runtime(a));
        g_assert_nonnull(rrpb_lease_runtime(d));
        /* Only the loaded module is authoritative about socket identities.
         * This inventory is usable by TUI and server without GTK. */
        rrpb_pin_info pins[8] = {{0}};
        g_assert_cmpuint(rrpb_lease_pins(d, pins, G_N_ELEMENTS(pins)), ==, 5);
        g_assert_cmpstr(pins[0].id, ==, "input.pcm");
        g_assert_cmpuint(pins[0].socket_id, ==,
                         rrpb_pin_socket_id("input.pcm"));
        /* Persisted socket identities must not drift if hash code changes. */
        g_assert_cmpuint(pins[0].socket_id, ==, UINT32_C(0x6247ab65));
        g_assert_cmpuint(pins[0].socket_id, !=,
                         rrpb_pin_socket_id("output.pcm"));
        g_assert_cmpuint(rrpb_pin_socket_id(""), ==, 0);
        g_assert_cmpuint(pins[0].accepted_types, ==, 1u << 3);
        g_assert_false(pins[0].output);
        g_assert_cmpstr(pins[4].id, ==, "output.detect");
        g_assert_cmpuint(pins[4].socket_id, ==,
                         rrpb_pin_socket_id("output.detect"));
        g_assert_cmpuint(pins[4].accepted_types, ==, 1u << 1);
        g_assert_true(pins[4].output);
        g_assert_cmpuint(pins[4].role, ==, 0); /* no guessed PTT/COS role */
        g_assert_cmpuint(rrpb_lease_pins(d, pins, 1), ==, 5);
        g_assert_cmpstr(pins[0].id, ==, "input.pcm");
        g_assert_cmpuint(rrpb_lease_pins(output_sw, pins, G_N_ELEMENTS(pins)), >, 0);
        g_assert_cmpuint(rrpb_lease_pins(l, pins, G_N_ELEMENTS(pins)), ==, 0);
        g_assert_null(rrpb_lease_runtime(l));
        g_assert_null(rrpb_lease_runtime(sw));
        g_assert_null(rrpb_lease_runtime(t));
        g_assert_nonnull(rrpb_lease_runtime(f));
        g_assert_nonnull(rrpb_lease_runtime(tone));
        g_assert_nonnull(rrpb_lease_multiport(output_sw));
        g_assert_nonnull(rrpb_lease_multiport(input_sw));
        const rr_block_plugin_api_v1_t *runtime = rrpb_lease_runtime(a);
        rr_block_plugin_instance_v1_t config = { "scan.audio", 16000, 1 };
        void *instance = runtime->create("rr-core:audio/squelch", &config);
        g_assert_nonnull(instance);
        float in[64] = {0}, out[64] = {0};
        g_assert_true(runtime->process(instance, in, out, 64, 0.5f));
        runtime->destroy(instance);
        g_assert_cmpuint(rrpb_registry_scan(r, path, &rejected), ==, 0);
        g_assert_cmpuint(rejected, ==, 0);
        rrpb_lease_release(a);rrpb_lease_release(d);
        rrpb_lease_release(l);rrpb_lease_release(sw);rrpb_lease_release(t);
        rrpb_lease_release(f);
        rrpb_lease_release(meter);
        rrpb_lease_release(generator);
        rrpb_lease_release(tone);
        rrpb_lease_release(output_sw);
        rrpb_lease_release(input_sw);
    }
    rrpb_registry_free(r);
    g_free(path);
    puts("Patchbay module directory scan passed");
    return 0;
}
