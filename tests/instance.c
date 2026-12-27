/* SPDX-License-Identifier: MIT */
#include <rrpb/instance.h>
#include <glib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
    if (argc != 3) return 2;
    rrpb_registry *registry = rrpb_registry_new(NULL);
    char *error = NULL;
    g_assert_nonnull(registry);
    g_assert_null(rrpb_instance_create(registry, "rr-core:audio/squelch",
                                       "test.1", 16000, 1, &error));
    g_assert_nonnull(error);
    g_clear_pointer(&error, g_free);
    g_assert_true(rrpb_registry_load(registry, argv[1], &error));
    g_assert_null(error);
    rrpb_instance *instance = rrpb_instance_create(
        registry, "rr-core:audio/squelch", "test.1", 16000, 1, &error);
    g_assert_nonnull(instance);
    g_assert_null(error);
    g_assert_cmpuint(rrpb_instance_generation(instance), ==, 2026122701ULL);
    g_assert_cmpstr(rrpb_instance_type_id(instance), ==,
                    "rr-core:audio/squelch");
    float in[64], out[64];
    for (unsigned i = 0; i < 64; ++i) in[i] = sinf(i * .05f);
    g_assert_true(rrpb_instance_process(instance, in, out, 64, .8f));
    g_assert_false(rrpb_instance_process(instance, in, out, 321, .8f));
    /* CNG exposes a numeric state that must survive a generation swap. */
    rrpb_instance *cng = rrpb_instance_create(
        registry, "rr-core:audio/cng", "test.cng", 16000, 1, &error);
    g_assert_nonnull(cng);
    g_assert_true(rrpb_instance_set_number(cng, "level_db", -62.0));
    double level = 0;
    g_assert_true(rrpb_instance_get_number(cng, "level_db", &level));
    g_assert_cmpfloat(level, ==, -62.0);
    g_assert_true(rrpb_registry_load(registry, argv[2], &error));
    g_assert_null(error);
    g_assert_false(rrpb_instance_replace_live(instance, registry, 0, &error));
    g_assert_nonnull(error);
    g_clear_pointer(&error, g_free);
    g_assert_cmpuint(rrpb_instance_generation(instance), ==, 2026122701ULL);
    /* The live gate drains all callbacks before migration. */
    g_assert_true(rrpb_instance_replace_live(instance, registry, 1000, &error));
    g_assert_null(error);
    g_assert_cmpuint(rrpb_instance_generation(instance), ==, 2026122702ULL);
    g_assert_true(rrpb_instance_replace_live(cng, registry, 1000, &error));
    g_assert_null(error);
    g_assert_cmpuint(rrpb_instance_generation(cng), ==, 2026122702ULL);
    level = 0;
    g_assert_true(rrpb_instance_get_number(cng, "level_db", &level));
    g_assert_cmpfloat(level, ==, -62.0);
    g_assert_true(rrpb_instance_process(instance, in, out, 64, .8f));
    for (unsigned i = 0; i < 64; ++i) g_assert_true(isfinite(out[i]));
    g_assert_true(rrpb_instance_replace_live(instance, registry, 1000, &error));
    g_assert_null(error);
    g_assert_cmpuint(rrpb_registry_collect(registry), ==, 1);
    rrpb_instance_destroy_quiesced(cng);
    rrpb_instance_destroy_quiesced(instance);
    rrpb_registry_free(registry);
    puts("PASS: external processor creation and quiesced generation swap");
    return 0;
}
