/* SPDX-License-Identifier: MIT */
/* Simulated live host: a new package DSO replaces a processing instance
 * without stopping the owning process or changing its graph identity. */
#include <rrpb/watch.h>
#include <rrpb/handoff.h>
#include <glib.h>
#include <gio/gio.h>
#include <gmodule.h>
#include <glib/gstdio.h>
#include <stdio.h>

typedef struct {
    rrpb_registry *registry;
    rrpb_live_block block;
    rrpb_graph_barrier barrier;
    GMainLoop *loop;
    bool parked;
    bool timed_out;
    int transferred;
    unsigned accepted;
    unsigned rejected;
} fixture;
static bool pause_graph(void *arg) {
    fixture *f = arg;
    g_assert_false(f->parked);
    f->parked = true;
    return true;
}
static void resume_graph(void *arg) {
    fixture *f = arg;
    g_assert_true(f->parked);
    f->parked = false;
}
static void on_discovered(unsigned loaded, unsigned rejected, void *arg) {
    fixture *f = arg;
    f->accepted += loaded;
    f->rejected += rejected;
    char *error = NULL;
    f->transferred = rrpb_registry_handoff(
        f->registry, &f->block, 1, &f->barrier, &error);
    g_assert_null(error);
    g_assert_cmpint(f->transferred, ==, 1);
    g_main_loop_quit(f->loop);
}
static gboolean timeout_cb(gpointer arg) {
    fixture *f = arg;
    f->timed_out = true;
    g_main_loop_quit(f->loop);
    return G_SOURCE_REMOVE;
}
int main(int argc, char **argv) {
    g_assert_cmpint(argc, ==, 3);
    fixture f = {0};
    f.registry = rrpb_registry_new(NULL);
    f.loop = g_main_loop_new(NULL, FALSE);
    f.barrier = (rrpb_graph_barrier){pause_graph, resume_graph, &f};
    char *error = NULL;
    g_assert_true(rrpb_registry_load(f.registry, argv[1], &error));
    g_assert_null(error);
    f.block.type_id = "rr-core:audio/squelch";
    f.block.config = (rr_block_plugin_instance_v1_t){"running.squelch",16000,1};
    f.block.lease = rrpb_registry_acquire(f.registry, f.block.type_id);
    g_assert_nonnull(f.block.lease);
    const rr_block_plugin_api_v1_t *api = rrpb_lease_runtime(f.block.lease);
    f.block.instance = api->create(f.block.type_id, &f.block.config);
    g_assert_nonnull(f.block.instance);
    float in[320] = {0}, out[320] = {0};
    g_assert_true(api->process(f.block.instance, in, out, 320, 0.5f));
    uint64_t old_gen = rrpb_lease_module(f.block.lease)->generation;
    char *directory = g_dir_make_tmp("rrpb-live-XXXXXX", NULL);
    g_assert_nonnull(directory);
    rrpb_watch *watch = rrpb_watch_new(f.registry, directory,
                                       on_discovered, &f, NULL);
    g_assert_nonnull(watch);
    char *basename = g_path_get_basename(argv[2]);
    char *dest = g_build_filename(directory, basename, NULL);
    g_free(basename);
    GFile *source = g_file_new_for_path(argv[2]);
    GFile *target = g_file_new_for_path(dest);
    g_assert_true(g_file_copy(source, target, G_FILE_COPY_NONE, NULL,
                              NULL, NULL, NULL));
    guint timer = g_timeout_add_seconds(5, timeout_cb, &f);
    g_main_loop_run(f.loop);
    if (!f.timed_out) g_source_remove(timer);
    g_assert_false(f.timed_out);
    g_assert_cmpuint(f.accepted, ==, 1);
    g_assert_cmpuint(f.rejected, ==, 0);
    g_assert_false(f.parked);
    g_assert_true(rrpb_lease_module(f.block.lease)->generation > old_gen);
    api = rrpb_lease_runtime(f.block.lease);
    g_assert_true(api->process(f.block.instance, in, out, 320, 0.5f));
    api->destroy(f.block.instance);
    rrpb_lease_release(f.block.lease);
    rrpb_watch_free(watch);
    g_assert_true(pause_graph(&f));
    g_assert_cmpuint(rrpb_registry_collect(f.registry), ==, 1);
    resume_graph(&f);
    rrpb_registry_free(f.registry);
    g_object_unref(source);
    g_object_unref(target);
    g_unlink(dest);
    g_rmdir(directory);
    g_free(dest);
    g_free(directory);
    g_main_loop_unref(f.loop);
    puts("PASS: watched package upgrade hot-swapped a live processor without restart");
    return 0;
}
