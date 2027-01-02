/* SPDX-License-Identifier: MIT */
#ifndef RRPB_BAND_SELECTOR_H
#define RRPB_BAND_SELECTOR_H
#include <rrpb/abi.h>
#include <stddef.h>
#include <stdint.h>

#define RRPB_BAND_SELECTOR_ABI_VERSION 1u
#define RRPB_BAND_SELECTOR_OUTPUTS 8u

/* Explicit, user-configured half-open ranges [start_hz, stop_hz).
 * An unused output has both endpoints zero. No default HF band plan:
 * hardware band filters vary by board, revision and operator wiring. */
typedef struct {
    uint64_t start_hz, stop_hz;
} rrpb_band_range_v1;

typedef struct {
    uint32_t size, abi_version;
    const char *type_id;
    const char *frequency_input; /* 'FREQUENCY' number, absolute Hz */
    const char *const *outputs; /* BAND1..BAND8, stable pins */
    uint32_t output_count;
    /* Returns false for malformed ranges or invalid frequency; ALL
     * output values become zero on failure. An unmatched finite
     * frequency succeeds but outputs are all zero. */
    bool (*evaluate)(double frequency_hz,
                     const rrpb_band_range_v1 *ranges, uint32_t range_count,
                     double *outputs, uint32_t output_capacity);
} rrpb_band_selector_api_v1;

typedef const rrpb_band_selector_api_v1 *
    (*rrpb_band_selector_entry_v1_fn)(uint32_t version);
RRPB_EXPORT const rrpb_band_selector_api_v1 *
rrpb_band_selector_entry_v1(uint32_t version);
#endif
