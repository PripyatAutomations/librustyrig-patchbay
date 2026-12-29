/* SPDX-License-Identifier: MIT */
#ifndef RRPB_LOGIC_SIGNAL_H
#define RRPB_LOGIC_SIGNAL_H
/* Typed signal execution on the existing gate:AND/OR/... block IDs.
 * The host owns graph wiring and negotiates exactly one payload type per
 * gate instance. The logic module owns only the pure gating operation.
 * Boolean-only gates continue to use rrpb_control_api_v1.
 */
#include <rrpb/abi.h>
#include <stdint.h>
#define RRPB_LOGIC_SIGNAL_ABI_VERSION 1u

typedef enum {
    RRPB_LOGIC_PCM_F32 = 1, /* interleaved float frames, channels supplied */
    RRPB_LOGIC_EVENT = 2,   /* opaque whole events, not PCM samples */
    RRPB_LOGIC_NUMBER = 3,  /* opaque numeric values */
    RRPB_LOGIC_IQ_F32 = 4   /* interleaved I/Q float frames */
} rrpb_logic_signal_type;

typedef struct {
    uint32_t type;       /* one fixed type per graph instance */
    uint32_t channels;   /* PCM channels; IQ uses paired samples */
    uint32_t frames;     /* frames, not bytes */
    const void *data;    /* borrowed input, never modified */
    size_t bytes;        /* checked against frames and channels */
    bool valid;
} rrpb_logic_signal_input;

typedef struct {
    void *data;          /* host-owned output buffer of capacity bytes */
    size_t capacity;
    size_t bytes;        /* 0 for suppressed events */
    bool valid;
} rrpb_logic_signal_output;

/* Host-owned per-instance ramp state; reset on graph reconfiguration,
 * but preserve across successive PCM buffers and module hot replacement. */
typedef struct {
    float gain;
    bool initialized;
} rrpb_logic_signal_ramp;

typedef struct {
    uint32_t size, abi_version;
    /* Evaluate this gate's normal Boolean controls (0..10 V, 5 V
     * threshold), then pass or mute the typed signal. Controls MUST NOT
     * include the signal payload itself.
     * Invalid/missing controls fail closed, even for inverted gates.
     * For PCM/IQ, muted outputs remain valid zero-filled frames to
     * preserve the graph clock. Other types are suppressed (invalid).
     * Processing is allocation-free, reentrant and RT-safe. */
    bool (*process)(const char *gate_type, const double *controls,
                    uint32_t control_count,
                    const rrpb_logic_signal_input *in,
                    rrpb_logic_signal_output *out);
    /* Smooth PCM/IQ gating, with fade_frames computed from the negotiated
     * stream rate (e.g. 5 ms at 44.1 or 48 kHz). No fixed clock assumed.
     * Frame boundaries and interleaved channel pairs remain intact. */
    bool (*process_smooth)(const char *gate_type, const double *controls,
                           uint32_t control_count,
                           const rrpb_logic_signal_input *in,
                           rrpb_logic_signal_output *out,
                           rrpb_logic_signal_ramp *ramp,
                           uint32_t fade_frames);
} rrpb_logic_signal_api_v1;

typedef const rrpb_logic_signal_api_v1 *
    (*rrpb_logic_signal_entry_v1_fn)(uint32_t version);
RRPB_EXPORT const rrpb_logic_signal_api_v1 *
rrpb_logic_signal_entry_v1(uint32_t version);
#endif
