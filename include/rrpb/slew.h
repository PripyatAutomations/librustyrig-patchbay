/* SPDX-License-Identifier: MIT */
#ifndef RRPB_SLEW_H
#define RRPB_SLEW_H
/* Stateful, host-neutral CV limiter. Both local and remote graph hosts
 * retain state and own scheduling, graph identity, wires, and PTT policy.
 * All times are monotonic milliseconds; never use wall clock timestamps.
 */
#include <rrpb/abi.h>
#include <stdint.h>
#define RRPB_SLEW_ABI_VERSION 1u
#define RRPB_SLEW_TYPE "control:slew"
typedef struct {
    uint32_t size;
    uint32_t initialized;
    int64_t last_ms;
    double output;
} rrpb_slew_state_v1;
typedef struct {
    uint32_t size;
    /* 0..10 V traversal duration; 0 = immediate on that edge.
     * Setting 1000 means 0 to 10 V requires one second. */
    double rise_ms, fall_ms;
    double minimum, maximum; /* output clamp, 0 <= min < max <= 10 */
    double safe_value;       /* initial state and invalid-input reset */
} rrpb_slew_config_v1;
typedef struct {
    uint32_t size, abi_version;
    const char *provider_id;
    const char *type_id;
    const char *input_port;  /* IN: one numeric CV */
    const char *output_port; /* OUT: one numeric CV */
    /* Property surface shared by Local/Remote dialogs and RustyScript:
     * rise_ms, fall_ms, minimum, maximum, safe_value.
     * Updates are validated atomically; invalid edits leave state unchanged. */
    void (*defaults)(rrpb_slew_config_v1 *settings);
    bool (*property_set)(rrpb_slew_config_v1 *settings,
                         const char *name,double value);
    bool (*configure)(const rrpb_slew_config_v1 *settings);
    void (*reset)(rrpb_slew_state_v1 *state);
    /* Invalid input clears history and returns valid=false. A fresh valid
     * input begins at safe_value, not at target (no startup step).
     * On invalid arguments returns false and never publishes an output.
     * Hosts must retain state per instance, serialize calls, schedule ticks
     * even when target is constant, and never use OUT as a TX permission.
     */
    bool (*step)(rrpb_slew_state_v1 *state,
                 const rrpb_slew_config_v1 *settings,
                 bool input_valid, double target,
                 int64_t monotonic_ms, double *output, bool *valid);
} rrpb_slew_api_v1;
typedef const rrpb_slew_api_v1 *(*rrpb_slew_entry_v1_fn)(uint32_t);
RRPB_EXPORT const rrpb_slew_api_v1 *rrpb_slew_entry_v1(uint32_t version);
#endif
