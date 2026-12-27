/* SPDX-License-Identifier: MIT */
#include <rrpb/abi.h>
#include <rrpb/timer.h>
#include <limits.h>
#include <string.h>
#ifndef RRPB_GENERATION
#error "RRPB_GENERATION must be set"
#endif
#ifndef RRPB_SOURCE_REVISION
#define RRPB_SOURCE_REVISION "unknown"
#endif
static const rrpb_block_descriptor blocks[] = {
    { "timer:duration", "Duration", "Timers", 1 },
    { "timer:delay", "Delayed Trigger", "Timers", 1 },
    { "timer:repeat", "Repeating Trigger", "Timers", 1 },
    { "timer:daily", "Time of Day", "Timers", 1 },
    { "timer:solar", "Solar Timer", "Timers", 1 }
};
static bool known(const char *id) {
    if (!id) return false;
    for (size_t i=0;i<sizeof blocks/sizeof blocks[0];i++)
        if (!strcmp(id,blocks[i].type_id)) return true;
    return false;
}
static bool valid(const rrpb_timer_state_v1 *s) {
    return s && s->size==sizeof(*s) && s->status<=RRPB_TIMER_FIRED;
}
static bool reset(const char *id, rrpb_timer_state_v1 *s) {
    if (!known(id) || !s) return false;
    memset(s,0,sizeof(*s));
    s->size=sizeof(*s);
    return true;
}
static bool arm(const char *id, rrpb_timer_state_v1 *s,
                int64_t deadline, int64_t interval) {
    if (!known(id) || !valid(s) || interval<0 ||
        (!strcmp(id,"timer:repeat") ? interval==0 : interval!=0))
        return false;
    s->status=RRPB_TIMER_ARMED;
    s->next_ms=deadline;
    s->interval_ms=interval;
    return true;
}
static bool tick(const char *id, rrpb_timer_state_v1 *s,
                 int64_t now, bool *fired) {
    if (!known(id) || !valid(s) || !fired) return false;
    *fired=false;
    if (s->status!=RRPB_TIMER_ARMED || now<s->next_ms) return true;
    if (!strcmp(id,"timer:repeat")) {
        if (s->interval_ms<=0) return false;
        /* Division avoids O(n) catch-up loops after long suspends.
         * Unsigned difference avoids signed subtraction overflow. */
        uint64_t elapsed=(uint64_t)now-(uint64_t)s->next_ms;
        uint64_t periods=elapsed/(uint64_t)s->interval_ms+1u;
        uint64_t remaining=(uint64_t)INT64_MAX-(uint64_t)s->next_ms;
        if (s->next_ms<0) {
            /* Absolute next deadline may be negative; use a signed
             * widening-free bound via unsigned offset from INT64_MIN. */
            remaining=(uint64_t)INT64_MAX-(uint64_t)s->next_ms;
        }
        if (periods>remaining/(uint64_t)s->interval_ms) return false;
        s->next_ms=(int64_t)((uint64_t)s->next_ms+
                             periods*(uint64_t)s->interval_ms);
    } else {
        s->status=RRPB_TIMER_FIRED;
    }
    if (s->fires==UINT64_MAX) return false;
    s->fires++;
    *fired=true;
    return true;
}
static const rrpb_timer_api_v1 timer_api={
    .size=sizeof(rrpb_timer_api_v1),
    .abi_version=RRPB_TIMER_ABI_VERSION,
    .provider_id="rrpb.timers",
    .reset=reset,.arm=arm,.tick=tick
};
RRPB_EXPORT const rrpb_timer_api_v1 *rrpb_timer_entry_v1(uint32_t v) {
    return v==RRPB_TIMER_ABI_VERSION ? &timer_api : NULL;
}
static const rrpb_module_descriptor descriptor = {
    .size = sizeof(rrpb_module_descriptor),
    .abi_version = RRPB_MODULE_ABI_VERSION,
    .abi_fingerprint = RRPB_MODULE_ABI_FINGERPRINT,
    .module_id = "rrpb.timers",
    .generation = RRPB_GENERATION,
    .source_revision = RRPB_SOURCE_REVISION,
    .blocks = blocks,
    .block_count = sizeof blocks / sizeof blocks[0]
};
RRPB_EXPORT const rrpb_module_descriptor *rrpb_module_query(void) { return &descriptor; }
