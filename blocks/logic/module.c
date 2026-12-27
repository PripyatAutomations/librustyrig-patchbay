/* SPDX-License-Identifier: MIT */
#include <rrpb/abi.h>
#ifndef RRPB_GENERATION
#error "Define RRPB_GENERATION as an immutable YYYYMMDDNN value"
#endif
#ifndef RRPB_SOURCE_REVISION
#define RRPB_SOURCE_REVISION "unknown"
#endif
static const rrpb_block_descriptor blocks[] = {
    { "gate:AND", "AND", "Logic", 1 },
    { "gate:OR", "OR", "Logic", 1 },
    { "gate:XOR", "XOR", "Logic", 1 },
    { "gate:NOT", "NOT", "Logic", 1 },
    { "gate:NAND", "NAND", "Logic", 1 },
    { "gate:NOR", "NOR", "Logic", 1 },
    { "gate:XNOR", "XNOR", "Logic", 1 },
    { "true", "TRUE", "Constants", 1 },
    { "false", "FALSE", "Constants", 1 }
};
/* Descriptors only in this bootstrap. Execution stays with existing host
 * until block callbacks and graph transaction migration are implemented. */
static const rrpb_module_descriptor descriptor = {
    .size = sizeof(rrpb_module_descriptor),
    .abi_version = RRPB_MODULE_ABI_VERSION,
    .abi_fingerprint = RRPB_MODULE_ABI_FINGERPRINT,
    .module_id = "rrpb.logic",
    .generation = RRPB_GENERATION,
    .source_revision = RRPB_SOURCE_REVISION,
    .blocks = blocks,
    .block_count = sizeof(blocks) / sizeof(blocks[0])
};
RRPB_EXPORT const rrpb_module_descriptor *rrpb_module_query(void) {
    return &descriptor;
}
