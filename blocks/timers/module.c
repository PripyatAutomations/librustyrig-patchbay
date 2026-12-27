/* SPDX-License-Identifier: MIT */
#include <rrpb/abi.h>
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
