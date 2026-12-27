/* SPDX-License-Identifier: MIT */
#ifndef RRPB_CONTROL_H
#define RRPB_CONTROL_H
/* Host-neutral CV/control operator ABI. No GTK, audio device or graph owner.
 * Values use 0..10 V conventions. The caller supplies input values in the
 * documented stable port order and retains ownership of wires and instances.
 * The module is stateless: a lease pins its code for each evaluation.
 */
#include <rrpb/abi.h>
#include <stdint.h>
#define RRPB_CONTROL_ABI_VERSION 1u
typedef struct {
    const char *type_id;             /* Stable persisted block type */
    const char *const *input_ports;  /* Ordered stable pin IDs */
    uint32_t input_count;
    const char *output_port;
} rrpb_control_class_v1;
typedef struct {
    uint32_t size, abi_version;
    const char *provider_id;
    const rrpb_control_class_v1 *classes;
    uint32_t class_count;
    /* Pure, reentrant, allocation-free, no graph mutation. */
    bool (*evaluate)(const char *type_id, const double *inputs,
                     uint32_t input_count, double *output);
} rrpb_control_api_v1;
typedef const rrpb_control_api_v1 *(*rrpb_control_entry_v1_fn)(uint32_t version);
/* Optional symbol exported by logic and routing families. */
RRPB_EXPORT const rrpb_control_api_v1 *rrpb_control_entry_v1(uint32_t version);
#endif
