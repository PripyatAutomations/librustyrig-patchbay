/* SPDX-License-Identifier: MIT */
#include <rrpb/loader.h>
#include <glib.h>
#include <gmodule.h>
#include <glib/gstdio.h>
#include <stdio.h>

static unsigned notified;
static void changed(unsigned added, unsigned rejected, void *user) {
    (void)rejected;
    (void)user;
    notified += added;
}
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    GError *failure = NULL;
    char *directory = g_dir_make_tmp("rrpb-watch-XXXXXX", &failure);
    g_assert_no_error(failure);
    g_assert_nonnull(directory);
    rrpb_registry *registry = rrpb_registry_new(NULL);
    char *error = NULL;
    rrpb_watch *watch = rrpb_registry_watch(registry, directory,
                                           changed, NULL, &error);
    g_assert_nonnull(watch);
    g_assert_null(error);
    g_assert_cmpuint(notified, ==, 0);
    gchar *bytes = NULL;
    gsize length = 0;
    g_assert_true(g_file_get_contents(argv[1], &bytes, &length, &failure));
    g_assert_no_error(failure);
    char *path = g_build_filename(directory, "rrpb-logic-2026122701." G_MODULE_SUFFIX, NULL);
    g_assert_true(g_file_set_contents(path, bytes, length, &failure));
    g_assert_no_error(failure);
    g_free(bytes);
    /* The GIO notification is delivered on this test's default context. */
    gint64 deadline = g_get_monotonic_time() + 3000000;
    while (!notified && g_get_monotonic_time() < deadline) {
        while (g_main_context_iteration(NULL, FALSE)) {}
        g_usleep(10000);
    }
    g_assert_cmpuint(notified, ==, 1);
    rrpb_lease *lease = rrpb_registry_acquire(registry, "gate:AND");
    g_assert_nonnull(lease);
    rrpb_lease_release(lease);
    rrpb_watch_free(watch);
    rrpb_registry_free(registry);
    g_assert_cmpint(g_remove(path), ==, 0);
    g_assert_cmpint(g_rmdir(directory), ==, 0);
    g_free(path);
    g_free(directory);
    puts("PASS: module hot discovery through GIO filesystem watch");
    return 0;
}
