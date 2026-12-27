/* SPDX-License-Identifier: MIT */
#include <rrpb/abi.h>
#include <rrpb/control.h>
#include <string.h>
#include <math.h>
#ifndef RRPB_GENERATION
#error "RRPB_GENERATION must be set"
#endif
#ifndef RRPB_SOURCE_REVISION
#define RRPB_SOURCE_REVISION "unknown"
#endif
/* Host-neutral A/B control selector. Graph identity, pins and wiring
 * remain host-owned; the selected numeric signal is pure/reentrant. */
static const char *const inputs[]={"A", "B", "SELECT"};
static const rrpb_control_class_v1 classes[]={
    {"switch:ab",inputs,3,"OUT"}
};
static bool switch_evaluate(const char *id, const double *v,
                            uint32_t count, double *out) {
    if (!id || strcmp(id,"switch:ab") || !v || count!=3 || !out ||
        !isfinite(v[0]) || !isfinite(v[1]) || !isfinite(v[2]))
        return false;
    *out=v[2]>=5. ? v[1] : v[0];
    return true;
}
static const rrpb_control_api_v1 control_api={
    .size=sizeof(rrpb_control_api_v1),
    .abi_version=RRPB_CONTROL_ABI_VERSION,
    .provider_id="rrpb.routing",
    .classes=classes,.class_count=1,
    .evaluate=switch_evaluate
};
RRPB_EXPORT const rrpb_control_api_v1 *rrpb_control_entry_v1(uint32_t version) {
    return version==RRPB_CONTROL_ABI_VERSION ? &control_api : NULL;
}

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
