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

/* Version 2 supports per-instance pin count. The host persists the selected
 * number of bands and each cutoff pair as block properties. A pin's identity
 * is its stable 1-based BANDn number; shrinking never renumbers other pins.
 * Physical GPIO links should be explicitly disconnected when their BANDn
 * pin is removed. Values are 0 V/10 V, not a relay output operation. */
#define RRPB_BAND_SELECTOR_ABI_VERSION_2 2u
#define RRPB_BAND_SELECTOR_MAX_OUTPUTS 32u
typedef struct {
    uint32_t size, abi_version;
    const char *type_id;
    const char *frequency_input;
    uint32_t min_outputs, max_outputs;
    /* Formats BAND1..BAND32 without heap allocation. Returns false when
     * the requested pin is outside the configured output count. */
    bool (*output_name)(uint32_t one_based_pin, uint32_t band_count,
                        char *name, size_t capacity);
    bool (*evaluate)(double frequency_hz,
                     const rrpb_band_range_v1 *ranges, uint32_t band_count,
                     double *outputs, uint32_t output_capacity);
} rrpb_band_selector_api_v2;
typedef const rrpb_band_selector_api_v2 *
    (*rrpb_band_selector_entry_v2_fn)(uint32_t version);
RRPB_EXPORT const rrpb_band_selector_api_v2 *
rrpb_band_selector_entry_v2(uint32_t version);

/* v3: properties that a host-side editor/store can discover without
 * depending on GTK or guessing pin names. The host owns persistence,
 * connection removal, and applying validated settings atomically. */
#define RRPB_BAND_SELECTOR_ABI_VERSION_3 3u
#define RRPB_BAND_SELECTOR_MAX_LABEL 48u

typedef struct {
    uint64_t low_hz;
    uint64_t high_hz;
    char label[RRPB_BAND_SELECTOR_MAX_LABEL];
} rrpb_band_setting_v3;

typedef struct {
    uint32_t band_count;
    rrpb_band_setting_v3 bands[RRPB_BAND_SELECTOR_MAX_OUTPUTS];
} rrpb_band_config_v3;

typedef enum {
    RRPB_BAND_PROPERTY_COUNT = 1,
    RRPB_BAND_PROPERTY_LOW_HZ,
    RRPB_BAND_PROPERTY_HIGH_HZ,
    RRPB_BAND_PROPERTY_LABEL
} rrpb_band_property_kind_v3;

typedef struct {
    char key[64]; /* band_count or band.N.low_hz / high_hz / label */
    char display_name[80];
    uint32_t kind;
    uint32_t band; /* 1 based; zero for band_count */
} rrpb_band_property_v3;

typedef struct {
    uint32_t size, abi_version;
    const char *type_id;
    uint32_t min_bands, max_bands;
    /* Configuration is self-contained and can be value-copied into the
     * graph model; no callbacks or heap allocations to persist. */
    bool (*validate)(const rrpb_band_config_v3 *);
    uint32_t (*property_count)(uint32_t band_count);
    bool (*property_at)(uint32_t band_count, uint32_t index,
                        rrpb_band_property_v3 *);
    bool (*output_name)(uint32_t pin, uint32_t band_count,
                        char *name, size_t capacity);
    bool (*evaluate)(double frequency_hz, const rrpb_band_config_v3 *,
                     double *outputs, uint32_t output_capacity);
} rrpb_band_selector_api_v3;

typedef const rrpb_band_selector_api_v3 *
    (*rrpb_band_selector_entry_v3_fn)(uint32_t version);
RRPB_EXPORT const rrpb_band_selector_api_v3 *
rrpb_band_selector_entry_v3(uint32_t version);
#endif
