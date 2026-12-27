/* SPDX-License-Identifier: MIT */
#ifndef RRPB_GENERATOR_H
#define RRPB_GENERATOR_H
#include <rrpb/abi.h>
#include <rrpb/block.runtime.h>
#include <stdint.h>
#include <stddef.h>
#define RRPB_GENERATOR_ABI_VERSION 1u
/* Generator instances are module-owned. The host owns sample clocks,
 * wiring, silence policy, PTT and operator controls. Callback render is
 * allocation-free and safe for the PCM worker under a generation lease. */
typedef struct {
    uint32_t size, abi_version;
    const char *provider_id;
    void *(*create)(const char *type_id, uint32_t rate,
                    uint32_t channels, uint32_t seed);
    bool (*configure)(void *instance,double level,double frequency,
                      double second,double sweep_end,double seconds);
    bool (*render)(void *instance,int16_t *out,size_t frames);
    bool (*save_state)(const void *instance,rr_block_plugin_state_v1_t *state);
    bool (*load_state)(void *instance,const rr_block_plugin_state_v1_t *state);
    void (*destroy)(void *instance);
    bool (*supports)(const char *type_id);
} rrpb_generator_api_v1;
typedef const rrpb_generator_api_v1 *(*rrpb_generator_entry_v1_fn)(uint32_t);
RRPB_EXPORT const rrpb_generator_api_v1 *rrpb_generator_entry_v1(uint32_t);
#endif
