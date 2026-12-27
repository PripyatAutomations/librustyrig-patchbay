/* SPDX-License-Identifier: MIT */
#ifndef RRPB_WATCH_H
#define RRPB_WATCH_H
#include <rrpb/loader.h>
#include <gio/gio.h>

typedef struct rrpb_watch rrpb_watch;
/* Called on the creating thread's GLib main context, AFTER fresh compatible
 * generations have been registered. It is a notification, not a graph
 * mutation. Host may request handoff on its owning control thread.
 */
typedef void (*rrpb_watch_new_modules_fn)(unsigned loaded, unsigned rejected,
                                          void *user);

/* Monitor a single administrator-owned module directory. Repeated dpkg
 * writes/renames are debounced. Package upgrades need no process restart;
 * the graph owner remains responsible for quiescent handoff.
 * The creating GLib main context must be running.
 */
rrpb_watch *rrpb_watch_new(rrpb_registry *registry, const char *directory,
                            rrpb_watch_new_modules_fn notify, void *user,
                            GError **error);
void rrpb_watch_free(rrpb_watch *watch);
#endif
