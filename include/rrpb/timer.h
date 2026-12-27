/* SPDX-License-Identifier: MIT */
#ifndef RRPB_TIMER_H
#define RRPB_TIMER_H
#include <rrpb/abi.h>
#include <stdint.h>
/* The host supplies monotonic milliseconds for intervals, and wall-clock
 * milliseconds for calendar deadlines. Never mix the two clock domains.
 * The module owns transitions; the host owns scheduling and graph delivery. */
#define RRPB_TIMER_ABI_VERSION 1u
typedef enum {
    RRPB_TIMER_IDLE=0, RRPB_TIMER_ARMED=1, RRPB_TIMER_FIRED=2
} rrpb_timer_status;
typedef struct {
    uint32_t size;
    uint32_t status;
    int64_t next_ms;
    int64_t interval_ms;
    uint64_t fires;
} rrpb_timer_state_v1;
typedef struct {
    uint32_t size, abi_version;
    const char *provider_id;
    /* Initialize an idle timer instance. */
    bool (*reset)(const char *type_id, rrpb_timer_state_v1 *state);
    /* Arm at an absolute deadline in the caller's chosen clock domain.
     * timer:repeat requires interval_ms > 0. All others require 0.
     * For timer:daily and timer:solar the host computes each deadline. */
    bool (*arm)(const char *type_id, rrpb_timer_state_v1 *state,
                int64_t deadline_ms, int64_t interval_ms);
    /* At most one event per tick. Repeating timers coalesce late ticks,
     * advancing to the first deadline strictly after now; a false return
     * signals invalid arguments or clock overflow, not "not due". */
    bool (*tick)(const char *type_id, rrpb_timer_state_v1 *state,
                 int64_t now_ms, bool *fired);
} rrpb_timer_api_v1;
typedef const rrpb_timer_api_v1 *(*rrpb_timer_entry_v1_fn)(uint32_t version);
RRPB_EXPORT const rrpb_timer_api_v1 *rrpb_timer_entry_v1(uint32_t version);
#endif
