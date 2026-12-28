/* SPDX-License-Identifier: MIT */
#ifndef RRPB_SWITCH_H
#define RRPB_SWITCH_H
#include <rrpb/abi.h>
#define RRPB_SWITCH_ABI_VERSION 1u
#define RRPB_SWITCH_MAX 8u
/* Signal IDs and format IDs are the graph's stable IDs. Zero signal
 * denotes an unconnected input. No switch-specific signal enumeration:
 * new graph signals are supported without changing this ABI.
 * Zero rate/format/channels means unspecified, not implicit conversion. */
typedef struct {
   uint32_t signal, format, rate, channels;
} rrpb_switch_contract;
typedef struct {
   const char *type_id;
   uint32_t inputs, outputs;
   bool ab;
} rrpb_switch_class;
/* Source indices are 1-based, zero = unavailable. All output sockets
 * expose contract even when not selected. Never publish an inactive
 * output as a valid zero/false/empty value. */
typedef struct {
   rrpb_switch_contract contract;
   uint32_t active;
   uint32_t source[RRPB_SWITCH_MAX];
   bool select_b;
} rrpb_switch_plan;
typedef struct {
   uint32_t abi_version, size;
   const rrpb_switch_class *classes;
   uint32_t class_count;
   /* Pure and allocation-free. All connected data inputs must agree.
    * The graph supplies upstream contracts, never downstream guesses.
    * Unconnected inputs do not constrain the result. */
   bool (*negotiate)(const char *type_id,
                     const rrpb_switch_contract *inputs, uint32_t count,
                     rrpb_switch_contract *output);
   /* valid_inputs names currently available input payloads, not wires.
    * selected: 0=Off, 1..N for numbered switches; 0..1000 for A/B CV.
    * prev_b is caller-owned hysteresis state, saved with the instance.
    * Hosts forward their original typed payload using source[]; no
    * reinterpretation, conversion, retention or allocation is needed.
    * Continuous PCM A/B may use the separate existing crossfade ABI. */
   bool (*route)(const char *type_id,
                 const rrpb_switch_contract *inputs, uint32_t count,
                 uint32_t valid_inputs, unsigned selected, bool prev_b,
                 rrpb_switch_plan *plan);
} rrpb_switch_api_v1;
typedef const rrpb_switch_api_v1 *(*rrpb_switch_entry_v1_fn)(uint32_t version);
/* Synchronous borrowed payload. A host's output callback must still
 * validate the downstream contract and authorize any hardware/PTT sink.
 * Output is a 1-based stable data-pin ordinal, never the SELECT pin. */
typedef bool (*rrpb_switch_emit_fn)(unsigned output,
                                   const rrpb_switch_contract *contract,
                                   const void *payload,size_t bytes,void *user);
#endif
