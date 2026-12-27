/* SPDX-License-Identifier: MIT */
#include <rrpb/loader.h>
#include <glib.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
    rrpb_registry *registry;
    rrpb_lease *lease;
    const rrpb_module_descriptor *desc;
    char *error = NULL;
    if (argc != 2) return 2;
    registry = rrpb_registry_new(NULL);
    g_assert_nonnull(registry);
    g_assert_true(rrpb_registry_load(registry, argv[1], &error));
    g_assert_null(error);
    lease = rrpb_registry_acquire(registry, "gate:AND");
    g_assert_nonnull(lease);
    desc = rrpb_lease_module(lease);
    g_assert_cmpstr(desc->module_id, ==, "rrpb.logic");
    g_assert_cmpstr(rrpb_lease_block(lease)->type_id, ==, "gate:AND");
    g_assert_false(rrpb_registry_load(registry, argv[1], &error));
    g_assert_nonnull(error);
    g_free(error);
    g_assert_cmpuint(rrpb_registry_collect(registry), ==, 0);
    rrpb_lease_release(lease);
    g_assert_cmpuint(rrpb_registry_collect(registry), ==, 0);
    rrpb_registry_free(registry);
    puts("Patchbay module loader smoke test passed");
    return 0;
}
