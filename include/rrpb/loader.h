/* SPDX-License-Identifier: MIT */
#ifndef RRPB_LOADER_H
#define RRPB_LOADER_H
#include <rrpb/abi.h>
#include <rrpb/block.runtime.h>
typedef struct rrpb_registry rrpb_registry;
typedef struct rrpb_lease rrpb_lease;
rrpb_registry *rrpb_registry_new(const rrpb_host_api *host);
void rrpb_registry_free(rrpb_registry *registry);
/* Load a new immutable, versioned path. Does not unload a live generation.
 * Returns false for incompatible modules, duplicate generations, or errors.
 * The optional error is allocated with g_malloc and freed with g_free.
 */
bool rrpb_registry_load(rrpb_registry *registry, const char *path, char **error);
/* Scan one administrator-trusted absolute directory for immutable
 * rrpb-<family>-YYYYMMDDNN.<platform extension> files. Never follows
 * symlinks; duplicate loaded paths are skipped. Untrusted or malformed
 * candidates are ignored. Returns the number newly registered.
 * 'rejected' receives the number of matching files that failed validation.
 * A filesystem monitor or Config > Plugins command may invoke this after
 * package installation; this scan alone never swaps running graph instances.
 */
unsigned rrpb_registry_scan(rrpb_registry *registry, const char *directory,
                            unsigned *rejected);
/* Acquires the newest registered implementation of a stable block type.
 * The lease pins its library and all descriptor/function pointers.
 */
/* Optional GIO filesystem monitor on a trusted module directory.
 * Notifications are dispatched on the owning GLib main context and only
 * register new immutable generations; running instances are NOT swapped.
 * Call rrpb_watch_free() before freeing the registry. Never watch arbitrary
 * directories supplied by graph files or remote clients. */
typedef struct rrpb_watch rrpb_watch;
typedef void (*rrpb_watch_changed_fn)(unsigned added, unsigned rejected,
                                      void *user_data);
rrpb_watch *rrpb_registry_watch(rrpb_registry *registry,
                                const char *directory,
                                rrpb_watch_changed_fn changed,
                                void *user_data, char **error);
void rrpb_watch_free(rrpb_watch *watch);
rrpb_lease *rrpb_registry_acquire(rrpb_registry *registry, const char *type_id);
/* Pin one exact module generation for host-controlled migration/rollback.
 * Returns NULL when that generation does not provide the requested type.
 * Generation 0 is invalid; use rrpb_registry_acquire() for the newest.
 * Leases must outlive every instance and callback using that generation.
 */
rrpb_lease *rrpb_registry_acquire_generation(rrpb_registry *registry,
                                            const char *type_id,
                                            uint64_t generation_id);
const rrpb_block_descriptor *rrpb_lease_block(const rrpb_lease *lease);
const rrpb_module_descriptor *rrpb_lease_module(const rrpb_lease *lease);
/* NULL for descriptor-only modules. Non-NULL processor callbacks are
 * validated against the stable block IDs during registration and remain
 * callable only while this generation's lease is held. */
const rr_block_plugin_api_v1_t *rrpb_lease_runtime(const rrpb_lease *lease);
void rrpb_lease_release(rrpb_lease *lease);
/* Unloads superseded generations with zero outstanding leases, only when
 * can_unload is true. Host must quiesce graph workers and callbacks first.
 * Old generations can remain mapped if the module refuses safe unload.
 */
unsigned rrpb_registry_collect(rrpb_registry *registry);
#endif
