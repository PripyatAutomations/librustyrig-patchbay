/* SPDX-License-Identifier: MIT */
#ifndef RRPB_METERS_H
#define RRPB_METERS_H
#include <rrpb/abi.h>
#include <stdint.h>
#include <stddef.h>
#define RRPB_METER_ABI_VERSION 1u
/* Host owns subscriptions, routing, UI and persistence. Meter APIs never
 * allocate, publish graph events or activate PTT. Invalid data is explicit. */
typedef struct {
    uint32_t size;
    double volts;
    double peak;
    double rms;
    uint64_t frames;
    bool valid;
} rrpb_meter_sample_v1;
typedef struct {
    uint32_t size, abi_version;
    const char *provider_id;
    bool (*cv)(double volts, bool connected, rrpb_meter_sample_v1 *out);
    /* Scalar float PCM, one channel. PCM full scale = 10 V peak.
     * A disconnected/zero-frame input is invalid, not zero volts. */
    bool (*pcm)(const float *samples, size_t frames, bool connected,
                rrpb_meter_sample_v1 *out);
    /* Zero-copy interleaved signed PCM for client/server audio capture. */
    bool (*pcm_s16)(const int16_t *samples, size_t frames,
                    unsigned channels, unsigned channel, bool connected,
                    rrpb_meter_sample_v1 *out);
} rrpb_meter_api_v1;
typedef const rrpb_meter_api_v1 *(*rrpb_meter_entry_v1_fn)(uint32_t version);
RRPB_EXPORT const rrpb_meter_api_v1 *rrpb_meter_entry_v1(uint32_t version);
#endif
