/* SPDX-License-Identifier: GPL-2.0-only */
#include <rrpb/loader.h>

bool rrpb_pcm_process(const rrpb_lease *lease, void *instance,
                      const float *in, float *out, size_t frames,
                      float control, const rrpb_pcm_property *props,
                      size_t count) {
   if (!lease || !instance || !in || !out || !frames ||
       frames > RR_BLOCK_PLUGIN_MAX_PROCESS_FRAMES) {
      return false;
   }
   const rr_block_plugin_api_v1_t *api = rrpb_lease_runtime(lease);
   if (!api || !api->process || (count && (!props || !api->set_number))) {
      return false;
   }
   for (size_t i = 0; i < count; i++) {
      if (!props[i].key || !api->set_number(instance, props[i].key, props[i].value)) {
         return false;
      }
   }
   return api->process(instance, in, out, frames, control);
}

bool rrpb_multiport_process(const rrpb_lease *lease, void *instance,
                            const float *const *inputs, uint32_t input_count,
                            float *const *outputs, uint32_t output_count,
                            size_t frames, unsigned selected,
                            uint32_t *active) {
   if (!active) {
      return false;
   }
   *active = 0;
   if (!lease || !instance || !inputs || !outputs || !input_count ||
       !output_count || input_count > RRPB_PCM_MULTIPORT_MAX ||
       output_count > RRPB_PCM_MULTIPORT_MAX || !frames ||
       frames > RR_BLOCK_PLUGIN_MAX_PROCESS_FRAMES) {
      return false;
   }
   const rrpb_pcm_multiport_api_v1_t *api = rrpb_lease_multiport(lease);
   if (!api || !api->process) {
      return false;
   }
   if (!api->process(instance, inputs, input_count, outputs, output_count,
                     frames, selected, active)) {
      *active = 0;
      return false;
   }
   return true;
}
