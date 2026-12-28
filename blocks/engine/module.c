/* SPDX-License-Identifier: GPL-2.0-only */
#include <rrpb/engine.h>
#ifndef RRPB_GENERATION
#error "RRPB_GENERATION must be defined"
#endif
#ifndef RRPB_SOURCE_REVISION
#define RRPB_SOURCE_REVISION "unknown"
#endif
static const rrpb_engine_api_v1 api = {
   .abi_version = RRPB_ENGINE_ABI_VERSION,
   .size = sizeof(api),
   .provider_id = "rrpb.engine",
#define RRPB_ENGINE_INIT(ret, name, params, args) .name = name,
   RRPB_ENGINE_FUNCTIONS(RRPB_ENGINE_INIT, RRPB_ENGINE_INIT)
#undef RRPB_ENGINE_INIT
};
static const rrpb_block_descriptor blocks[] = {
   {"rr-core:audio/mixer.mono", "Mono Mixer", "Mixers", 1},
   {"rr-core:audio/mixer.stereo", "Stereo Mixer", "Mixers", 1},
   {"rr-core:audio/resampler", "Resampler", "Resamplers", 1},
   {"rr-core:generator/oscillator", "I/Q Oscillator", "Generators", 1}
};
static const rrpb_module_descriptor descriptor = {
   .size = sizeof(descriptor),
   .abi_version = RRPB_MODULE_ABI_VERSION,
   .abi_fingerprint = RRPB_MODULE_ABI_FINGERPRINT,
   .module_id = "rrpb.engine",
   .generation = RRPB_GENERATION,
   .source_revision = RRPB_SOURCE_REVISION,
   .blocks = blocks,
   .block_count = sizeof(blocks) / sizeof(blocks[0])
};
RRPB_EXPORT const rrpb_module_descriptor *rrpb_module_query(void) {
   return &descriptor;
}
RRPB_EXPORT const rrpb_engine_api_v1 *rrpb_engine_entry_v1(uint32_t version) {
   return version == RRPB_ENGINE_ABI_VERSION ? &api : NULL;
}
