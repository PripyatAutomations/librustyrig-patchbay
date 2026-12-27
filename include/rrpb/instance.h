/* SPDX-License-Identifier: MIT */
#ifndef RRPB_INSTANCE_H
#define RRPB_INSTANCE_H
#include <rrpb/loader.h>

/* One executable block instance, bound to a registry generation lease.
 * The host owns the graph identity, wiring, permission checks and lifecycle.
 * No method in this interface is a concurrent graph/audio barrier.
 */
typedef struct rrpb_instance rrpb_instance;

/* Acquires the newest executable provider matching type_id and rate.
 * Caller passes a stable graph instance ID; no automatic builtin fallback. */
rrpb_instance *rrpb_instance_create(rrpb_registry *registry,
                                   const char *type_id,
                                   const char *instance_id,
                                   uint32_t rate, uint32_t channels,
                                   char **error);

/* Process may be called from a realtime audio thread only if the owning
 * host serializes lifetime and property updates against processing.
 * For frame counts above the provider maximum, host must chunk itself. */
bool rrpb_instance_process(rrpb_instance *instance, const float *input,
                           float *output, size_t frames, float control);
bool rrpb_instance_set_number(rrpb_instance *instance,
                              const char *property, double value);
bool rrpb_instance_get_number(const rrpb_instance *instance,
                              const char *property, double *value);
uint64_t rrpb_instance_generation(const rrpb_instance *instance);
const char *rrpb_instance_type_id(const rrpb_instance *instance);

/* Call ONLY after the host has quiesced this node and drained *all* active
 * process, event, script, and property callbacks that could reference it.
 * Prepare replacement state fully before destroying old instance.
 * An incompatibility or failed restore leaves the old instance untouched.
 * Published graph IDs and wires are never modified by this API.
 * Returns true for an already-current instance, or successful replacement.
 */
bool rrpb_instance_replace_quiesced(rrpb_instance *instance,
                                     rrpb_registry *registry,
                                     char **error);

/* Live swap for host-owned instances whose processing and property access
 * go exclusively through this wrapper. This closes the callback gate,
 * drains in-flight work without blocking PCM threads, and invokes the
 * quiesced migration. A failed migration resumes the original provider.
 * The caller must still coordinate TX/PTT and externally owned callbacks.
 * timeout_ms must be nonzero; failure leaves the old generation active.
 */
bool rrpb_instance_replace_live(rrpb_instance *instance,
                                 rrpb_registry *registry,
                                 unsigned timeout_ms, char **error);
/* Caller must quiesce and drain all outstanding references first. */
void rrpb_instance_destroy_quiesced(rrpb_instance *instance);
#endif
