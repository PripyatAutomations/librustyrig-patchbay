/* SPDX-License-Identifier: MIT */
#include <rrpb/watch.h>
#include <glib.h>

struct rrpb_watch {
    rrpb_registry *registry; /* borrowed; caller frees watch first */
    char *directory;
    GFileMonitor *monitor;
    GMainContext *context;
    GSource *debounce_source;
    rrpb_watch_new_modules_fn notify;
    void *user;
};

static gboolean rrpb_watch_rescan(gpointer user)
{
    rrpb_watch *watch = user;
    unsigned rejected = 0;
    g_source_unref(watch->debounce_source);
    watch->debounce_source = NULL;
    unsigned loaded = rrpb_registry_scan(watch->registry,
                                         watch->directory, &rejected);
    if (watch->notify && (loaded || rejected))
        watch->notify(loaded, rejected, watch->user);
    return G_SOURCE_REMOVE;
}

static void rrpb_watch_changed(GFileMonitor *monitor, GFile *file,
                               GFile *other_file, GFileMonitorEvent event,
                               gpointer user)
{
    (void)monitor;
    (void)file;
    (void)other_file;
    (void)event;
    rrpb_watch *watch = user;
    /* dpkg uses rename/write bursts; wait for the operation to settle.
     * Registry scan checks names, regular files and ABI before publishing.
     */
    if (watch->debounce_source) {
        g_source_destroy(watch->debounce_source);
        g_source_unref(watch->debounce_source);
    }
    watch->debounce_source = g_timeout_source_new(350);
    g_source_set_callback(watch->debounce_source, rrpb_watch_rescan, watch, NULL);
    /* g_timeout_add() would target the global default context, not
     * necessarily the graph owner that created the monitor. */
    g_source_attach(watch->debounce_source, watch->context);
}

rrpb_watch *rrpb_watch_new(rrpb_registry *registry, const char *directory,
                            rrpb_watch_new_modules_fn notify, void *user,
                            GError **error)
{
    if (!registry || !directory || !g_path_is_absolute(directory) ||
        g_file_test(directory, G_FILE_TEST_IS_SYMLINK) ||
        !g_file_test(directory, G_FILE_TEST_IS_DIR)) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                            "Module directory must be an absolute trusted directory");
        return NULL;
    }
    GFile *dir = g_file_new_for_path(directory);
    GFileMonitor *monitor = g_file_monitor_directory(
        dir, G_FILE_MONITOR_WATCH_MOVES, NULL, error);
    g_object_unref(dir);
    if (!monitor) return NULL;
    rrpb_watch *watch = g_new0(rrpb_watch, 1);
    watch->registry = registry;
    watch->directory = g_strdup(directory);
    watch->monitor = monitor;
    watch->context = g_main_context_ref_thread_default();
    watch->notify = notify;
    watch->user = user;
    g_signal_connect(monitor, "changed", G_CALLBACK(rrpb_watch_changed), watch);
    return watch;
}

void rrpb_watch_free(rrpb_watch *watch)
{
    if (!watch) return;
    if (watch->debounce_source) {
        g_source_destroy(watch->debounce_source);
        g_source_unref(watch->debounce_source);
    }
    g_signal_handlers_disconnect_by_data(watch->monitor, watch);
    g_file_monitor_cancel(watch->monitor);
    g_object_unref(watch->monitor);
    g_main_context_unref(watch->context);
    g_free(watch->directory);
    g_free(watch);
}
