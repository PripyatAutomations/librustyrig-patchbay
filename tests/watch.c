/* SPDX-License-Identifier: MIT */
#include <rrpb/watch.h>
#include <glib.h>
#include <gio/gio.h>
#include <gmodule.h>
#include <glib/gstdio.h>
#include <stdio.h>

typedef struct { GMainLoop *loop; unsigned loaded, rejected; bool timed_out; } state;
static void on_update(unsigned loaded, unsigned rejected, void *arg) {
    state *s = arg;
    g_assert_true(g_main_context_is_owner(g_main_loop_get_context(s->loop)));
    s->loaded += loaded;
    s->rejected += rejected;
    if (s->loaded) g_main_loop_quit(s->loop);
}
static gboolean on_timeout(gpointer arg) {
    state *s = arg;
    s->timed_out = true;
    g_main_loop_quit(s->loop);
    return G_SOURCE_REMOVE;
}
int main(int argc, char **argv) {
    g_assert_cmpint(argc, ==, 2);
    GError *error = NULL;
    char *dir = g_dir_make_tmp("rrpb-watch-XXXXXX", &error);
    g_assert_no_error(error);
    g_assert_nonnull(dir);
    rrpb_registry *registry = rrpb_registry_new(NULL);
    /* A real host may run its graph on a private context. Never iterate
     * the global default here: a wrongly attached debounce must fail. */
    GMainContext *context = g_main_context_new();
    g_main_context_push_thread_default(context);
    state s = {.loop = g_main_loop_new(context, FALSE)};
    rrpb_watch *watch = rrpb_watch_new(registry, dir, on_update, &s, &error);
    g_assert_no_error(error);
    g_assert_nonnull(watch);
    char *dest = g_build_filename(dir, "rrpb-audio-2026122701." G_MODULE_SUFFIX, NULL);
    GFile *src = g_file_new_for_path(argv[1]);
    GFile *dst = g_file_new_for_path(dest);
    g_assert_true(g_file_copy(src, dst, G_FILE_COPY_NONE, NULL,
                              NULL, NULL, &error));
    g_assert_no_error(error);
    GSource *timer = g_timeout_source_new_seconds(5);
    g_source_set_callback(timer, on_timeout, &s, NULL);
    g_source_attach(timer, context);
    g_main_loop_run(s.loop);
    g_source_destroy(timer);
    g_source_unref(timer);
    g_assert_false(s.timed_out);
    g_assert_cmpuint(s.loaded, ==, 1);
    g_assert_cmpuint(s.rejected, ==, 0);
    rrpb_lease *lease = rrpb_registry_acquire(registry, "rr-core:audio/squelch");
    g_assert_nonnull(lease);
    rrpb_lease_release(lease);
    rrpb_watch_free(watch);
    rrpb_registry_free(registry);
    g_object_unref(src);
    g_object_unref(dst);
    g_unlink(dest);
    g_rmdir(dir);
    g_free(dest);
    g_free(dir);
    g_main_loop_unref(s.loop);
    g_main_context_pop_thread_default(context);
    g_main_context_unref(context);
    puts("PASS: dpkg-style module creation triggers live registry refresh");
    return 0;
}
