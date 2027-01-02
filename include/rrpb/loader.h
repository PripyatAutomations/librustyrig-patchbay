/* SPDX-License-Identifier: MIT */
#ifndef RRPB_LOADER_H
#define RRPB_LOADER_H
#include <rrpb/abi.h>
#include <rrpb/block.runtime.h>
#include <rrpb/control.h>
#include <rrpb/logic.signal.h>
#include <rrpb/pcm.multiport.h>
#include <rrpb/switch.h>
#include <rrpb/timer.h>
#include <rrpb/slew.h>
#include <rrpb/tx.sequence.h>
#include <rrpb/meters.h>
#include <rrpb/generator.h>
#include <rrpb/radio.dsp.h>
typedef struct rrpb_registry rrpb_registry;
typedef struct rrpb_lease rrpb_lease;
typedef struct rrpb_engine_api_v1 rrpb_engine_api_v1;
/* Stable, owned-by-caller copy of the latest available block metadata.
 * No pointer here points into a shared library; safe to show after a reload.
 * Returns the total number of classes, even when capacity is insufficient.
 * Each class is returned once, selecting its highest loaded generation.
 */
typedef struct {
    char type_id[128], label[128], category[64], module_id[128];
    uint64_t generation;
    bool pcm_runtime, control_runtime;
} rrpb_catalog_entry;
size_t rrpb_registry_catalog(rrpb_registry *registry,
                             rrpb_catalog_entry *out, size_t capacity);
rrpb_registry *rrpb_registry_new(const rrpb_host_api *host);
void rrpb_registry_free(rrpb_registry *registry);
/* Load a new immutable, versioned path. Does not unload a live generation.
 * Returns false for incompatible modules, duplicate generations, or errors.
 * The optional error is allocated with g_malloc and freed with g_free.
 */
bool rrpb_registry_load(rrpb_registry *registry, const char *path, char **error);
/* Scan one administrator-trusted absolute directory for immutable
 * rrpb-<family>-YYYYMMDDNNNNNN.<platform extension> files (legacy ten-digit
 * generations also accepted). Never follows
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
rrpb_lease *rrpb_registry_acquire(rrpb_registry *registry, const char *type_id);
const rrpb_block_descriptor *rrpb_lease_block(const rrpb_lease *lease);
const rrpb_module_descriptor *rrpb_lease_module(const rrpb_lease *lease);
/* Runtime capabilities are independent of GTK and do not change the v1
 * catalog struct layout. A TUI or headless server can query each lease. */
enum {
    RRPB_CAP_PROCESSOR = 1u << 0,
    RRPB_CAP_CONTROL = 1u << 1,
    RRPB_CAP_MULTIPORT = 1u << 2,
    RRPB_CAP_TIMER = 1u << 3,
    RRPB_CAP_METER = 1u << 4,
    RRPB_CAP_GENERATOR = 1u << 5,
    RRPB_CAP_ENGINE = 1u << 6,
    RRPB_CAP_SWITCH = 1u << 7,
    RRPB_CAP_SLEW = 1u << 8,
    RRPB_CAP_TX_SEQUENCE = 1u << 9,
    RRPB_CAP_LOGIC_SIGNAL = 1u << 10,
    RRPB_CAP_RADIO_DSP = 1u << 11
};
uint32_t rrpb_lease_capabilities(const rrpb_lease *lease);
/* Radio providers have a distinct typed clock contract; never expose them
 * through the legacy PCM runtime or its fixed-rate pin adapter. */
const rrpb_radio_dsp_api *rrpb_lease_radio_dsp(const rrpb_lease *lease);
const rrpb_radio_class *rrpb_lease_radio_class(const rrpb_lease *lease);
/* NULL for descriptor-only modules. Non-NULL processor callbacks are
 * validated against the stable block IDs during registration and remain
 * callable only while this generation's lease is held. */
/* Snapshot the actual loaded provider's v1 fixed-type socket declarations.
 * Names are borrowed ONLY while the lease is held. The caller supplies the
 * buffer; no allocation, GTK, or terminal dependency. For v1 providers,
 * type masks contain exactly one concrete RR_SIGNAL_* bit and roles remain
 * GENERIC because v1 metadata does not declare PTT/COS semantic authority.
 * Class-specific stable string IDs are the source of truth (not labels).
 * Returns total ports, even if capacity is smaller; 0 if the class does
 * not expose runtime ports. A newer pin schema may add multi-type masks
 * without changing this fixed-type adapter. */
/* Stable module-local numeric socket identity derived only from the
 * provider's immutable symbol, never its ordinal or translated label.
 * Returns 0 for invalid/overlong symbols. FNV-1a collision checks happen
 * at module load; callers must not resolve collisions by re-numbering. */
uint32_t rrpb_pin_socket_id(const char *symbol);
typedef struct {
    const char *id;
    uint32_t socket_id; /* Stable across class reordering and reload. */
    uint32_t accepted_types; /* bit N = shared RR_SIGNAL_* type N */
    uint32_t role;           /* generic: not an implied PTT/COS grant */
    bool output;
    uint32_t channels;
} rrpb_pin_info;
size_t rrpb_lease_pins(const rrpb_lease *lease,
                       rrpb_pin_info *out, size_t capacity);
const rr_block_plugin_api_v1_t *rrpb_lease_runtime(const rrpb_lease *lease);
/* Headless logic/routing operator API. Always access through a live lease;
 * the module may be superseded but must not be unloaded while evaluated. */
const rrpb_control_api_v1 *rrpb_lease_control(const rrpb_lease *lease);
/* Typed execution on the same gate block IDs, pinned to this generation. */
const rrpb_logic_signal_api_v1 *rrpb_lease_logic_signal(const rrpb_lease *lease);
/* Optional multi-input/output PCM executor. As with the v1 processor API,
 * the host must hold a live lease and quiesce callbacks before retirement. */
const rrpb_pcm_multiport_api_v1_t *rrpb_lease_multiport(const rrpb_lease *lease);
/* Signal-independent switch planning, borrowed for the lease lifetime. */
const rrpb_switch_api_v1 *rrpb_lease_switch(const rrpb_lease *lease);
/* Forward a single arrival from an upstream data pin. The host retains
 * its immutable input-contract snapshot and serializes selector state.
 * Returns true for an intentional drop (Off/unselected) or successful
 * emission; false for invalid contracts or a rejected downstream call.
 * The emitted mask includes only accepted deliveries. No payload copies,
 * locks, allocations, or cached stale values. Never use this packet
 * adapter in place of the continuous PCM A/B crossfade. */
bool rrpb_switch_forward(const rrpb_lease *lease,
                         const rrpb_switch_contract *inputs,uint32_t count,
                         unsigned input,unsigned selected,bool *select_b,
                         const rrpb_switch_contract *arrival,
                         const void *payload,size_t bytes,
                         rrpb_switch_emit_fn emit,void *user,uint32_t *emitted);
/* Timer transition API is generation-pinned by the same lease. */
const rrpb_timer_api_v1 *rrpb_lease_timer(const rrpb_lease *lease);
/* Independent per-instance state retained by the Local or Remote host. */
const rrpb_slew_api_v1 *rrpb_lease_slew(const rrpb_lease *lease);
const rrpb_tx_sequence_api_v1 *rrpb_lease_tx_sequence(const rrpb_lease *lease);
const rrpb_meter_api_v1 *rrpb_lease_meter(const rrpb_lease *lease);
const rrpb_generator_api_v1 *rrpb_lease_generator(const rrpb_lease *lease);
/* The engine API table is borrowed until its generation lease is released. */
const rrpb_engine_api_v1 *rrpb_lease_engine(const rrpb_lease *lease);
/* Common PCM dispatch. The caller owns a live generation lease and must
 * serialize instance access (including property writes and telemetry reads)
 * across the entire logical frame. These functions allocate no memory,
 * take no locks and never select another provider. On failure, output PCM
 * is undefined and must not be published as processed audio. Property
 * writes are ordered, not a transactional configuration API.
 * Null individual multiport sockets are intentional; a failed call always
 * clears the active output mask. */
typedef struct {
    const char *key;
    double value;
} rrpb_pcm_property;
bool rrpb_pcm_process(const rrpb_lease *lease, void *instance,
                      const float *in, float *out, size_t frames,
                      float control, const rrpb_pcm_property *props,
                      size_t count);
bool rrpb_multiport_process(const rrpb_lease *lease, void *instance,
                            const float *const *inputs, uint32_t input_count,
                            float *const *outputs, uint32_t output_count,
                            size_t frames, unsigned selected,
                            uint32_t *active);
/* Prepared radio processor owns its generation lease and instance. All
 * operations are serialized by the host. No processing-time allocation.
 * Buffers must not overlap and capacities are in frames, not floats.
 * A failed process latches a fault until an explicit quiesced reset.
 * Destroy only after all callbacks have drained. */
typedef struct rrpb_radio_processor rrpb_radio_processor;
rrpb_radio_processor *rrpb_radio_processor_create(rrpb_registry *registry,
    const char *type_id, const rrpb_radio_config *cfg);
bool rrpb_radio_processor_process(rrpb_radio_processor *processor,
    const rrpb_radio_input *input, rrpb_radio_output *output);
bool rrpb_radio_processor_set_number(rrpb_radio_processor *processor,
    const char *key, double value);
bool rrpb_radio_processor_reset(rrpb_radio_processor *processor);
bool rrpb_radio_processor_faulted(const rrpb_radio_processor *processor);
void rrpb_radio_processor_destroy(rrpb_radio_processor *processor);
void rrpb_lease_release(rrpb_lease *lease);
/* Unloads superseded generations with zero outstanding leases, only when
 * can_unload is true. Host must quiesce graph workers and callbacks first.
 * Old generations can remain mapped if the module refuses safe unload.
 */
unsigned rrpb_registry_collect(rrpb_registry *registry);
#endif
