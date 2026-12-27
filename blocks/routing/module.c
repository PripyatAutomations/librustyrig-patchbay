/* SPDX-License-Identifier: MIT */
#include <rrpb/abi.h>
#ifndef RRPB_GENERATION
#error "RRPB_GENERATION must be set"
#endif
#ifndef RRPB_SOURCE_REVISION
#define RRPB_SOURCE_REVISION "unknown"
#endif
/* Stable IDs transferred from librustyui/core/patchbay.blocks.c.
 * Runtime execution still belongs to the host until the graph ABI is ready.
 */
static const rrpb_block_descriptor blocks[] = {
    { "switch:ab", "Switch, A/B", "Routing", 1 }
};
static const rrpb_module_descriptor descriptor = {
    .size = sizeof(rrpb_module_descriptor),
    .abi_version = RRPB_MODULE_ABI_VERSION,
    .abi_fingerprint = RRPB_MODULE_ABI_FINGERPRINT,
    .module_id = "rrpb.routing",
    .generation = RRPB_GENERATION,
    .source_revision = RRPB_SOURCE_REVISION,
    .blocks = blocks,
    .block_count = sizeof blocks / sizeof blocks[0]
};
RRPB_EXPORT const rrpb_module_descriptor *rrpb_module_query(void) { return &descriptor; }
