/* SPDX-License-Identifier: MIT */
#include <rrpb/loader.h>
#include <glib.h>
#include <stdio.h>

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    rrpb_registry *r = rrpb_registry_new(NULL);
    char *error = NULL;
    g_assert_nonnull(r);
    g_assert_true(rrpb_registry_load(r, argv[1], &error));
    g_assert_null(error);
    rrpb_lease *old = rrpb_registry_acquire(r, "gate:AND");
    g_assert_nonnull(old);
    const uint64_t old_id = rrpb_lease_module(old)->generation;
    g_assert_true(rrpb_registry_load(r, argv[2], &error));
    g_assert_null(error);
    rrpb_lease *latest = rrpb_registry_acquire(r, "gate:AND");
    g_assert_nonnull(latest);
    const uint64_t new_id = rrpb_lease_module(latest)->generation;
    g_assert_cmpuint(new_id, >, old_id);
    rrpb_lease *old_explicit = rrpb_registry_acquire_generation(r, "gate:AND", old_id);
    rrpb_lease *new_explicit = rrpb_registry_acquire_generation(r, "gate:AND", new_id);
    g_assert_nonnull(old_explicit);
    g_assert_nonnull(new_explicit);
    g_assert_cmpuint(rrpb_lease_module(old_explicit)->generation, ==, old_id);
    g_assert_cmpuint(rrpb_lease_module(new_explicit)->generation, ==, new_id);
    g_assert_cmpuint(rrpb_registry_collect(r), ==, 0);
    rrpb_lease_release(old_explicit);
    rrpb_lease_release(new_explicit);
    g_assert_cmpuint(rrpb_registry_collect(r), ==, 0); /* old pinned */
    rrpb_lease_release(old);
    g_assert_cmpuint(rrpb_registry_collect(r), ==, 1);
    g_assert_null(rrpb_registry_acquire_generation(r, "gate:AND", old_id));
    g_assert_cmpuint(rrpb_lease_module(latest)->generation, ==, new_id);
    rrpb_lease_release(latest);
    rrpb_registry_free(r);
    puts("Patchbay concurrent generations and retirement passed");
    return 0;
}
