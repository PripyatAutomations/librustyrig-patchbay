/* SPDX-License-Identifier: MIT */
#include <rrpb/loader.h>
#include <gio/gio.h>
#include <glib.h>

struct rrpb_watch {
    rrpb_registry *registry;
    GFileMonitor *monitor;
    char *directory;
    rrpb_watch_changed_fn changed;
    void *user_data;
};
static void on_module_file(GFileMonitor *monitor, GFile *file,
                           GFile *other_file, GFileMonitorEvent event,
                           gpointer user_data) {
    (void)monitor;
    (void)other_file;
    rrpb_watch *watch = user_data;
    if (event != G_FILE_MONITOR_EVENT_CREATED &&
        event != G_FILE_MONITOR_EVENT_MOVED_IN &&
        event != G_FILE_MONITOR_EVENT_CHANGES_DONE_HINT &&
        event != G_FILE_MONITOR_EVENT_ATTRIBUTE_CHANGED)
        return;
    char *name = g_file_get_basename(file);
    if (!name || !g_str_has_prefix(name, "rrpb-")) {
        g_free(name);
        return;
    }
    g_free(name);
    unsigned rejected = 0;
    unsigned added = rrpb_registry_scan(watch->registry, watch->directory,
                                        &rejected);
    if (watch->changed && (added || rejected))
        watch->changed(added, rejected, watch->user_data);
}
rrpb_watch *rrpb_registry_watch(rrpb_registry *registry,
                                const char *directory,
                                rrpb_watch_changed_fn changed,
                                void *user_data, char **error) {
    if (error) *error = NULL;
    if (!registry || !directory || !g_path_is_absolute(directory) ||
        g_file_test(directory, G_FILE_TEST_IS_SYMLINK) ||
        !g_file_test(directory, G_FILE_TEST_IS_DIR)) {
        if (error) *error = g_strdup("Module watch requires an existing trusted absolute directory");
        return NULL;
    }
    GFile *dir = g_file_new_for_path(directory);
    GError *failure = NULL;
    GFileMonitor *monitor = g_file_monitor_directory(
        dir, G_FILE_MONITOR_NONE, NULL, &failure);
    g_object_unref(dir);
    if (!monitor) {
        if (error) *error = g_strdup(failure ? failure->message : "Cannot monitor module directory");
        g_clear_error(&failure);
        return NULL;
    }
    rrpb_watch *watch = g_new0(rrpb_watch, 1);
    watch->registry = registry;
    watch->monitor = monitor;
    watch->directory = g_strdup(directory);
    watch->changed = changed;
    watch->user_data = user_data;
    g_signal_connect(monitor, "changed", G_CALLBACK(on_module_file), watch);
    unsigned rejected = 0;
    unsigned added = rrpb_registry_scan(registry, directory, &rejected);
    if (changed && (added || rejected))
        changed(added, rejected, user_data);
    return watch;
}
void rrpb_watch_free(rrpb_watch *watch) {
    if (!watch) return;
    g_file_monitor_cancel(watch->monitor);
    g_signal_handlers_disconnect_by_data(watch->monitor, watch);
    g_object_unref(watch->monitor);
    g_free(watch->directory);
    g_free(watch);
}
