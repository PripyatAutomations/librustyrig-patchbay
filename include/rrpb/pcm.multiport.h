// SPDX-License-Identifier: GPL-2.0-only
#ifndef RRPB_PCM_MULTIPORT_H
#define RRPB_PCM_MULTIPORT_H
/* Optional multi-socket PCM runtime. Does not change the v1 single-input
 * processor ABI. Graph IDs, wiring, clock conversion, control CV and
 * publication of each output remain the host's responsibility.
 * All pointers are borrowed for the duration of process(); callers hold
 * a generation lease and quiesce PCM callbacks before hot replacement. */
#include <rrpb/block.runtime.h>
#define RRPB_PCM_MULTIPORT_ABI_VERSION 1u
#define RRPB_PCM_MULTIPORT_MAX 8u
typedef struct {
   const char *type_id; /* stable, persisted type identity */
   const rr_block_plugin_port_v1_t *ports;
   uint32_t port_count;
   uint32_t pcm_inputs, pcm_outputs;
   uint32_t rate_min, rate_max;
} rrpb_pcm_multiport_class_v1_t;
typedef struct {
   uint32_t abi_version, struct_size;
   const char *provider_id, *provider_version;
   const rrpb_pcm_multiport_class_v1_t *classes;
   uint32_t class_count;
   void *(*create)(const char *type_id,
                   const rr_block_plugin_instance_v1_t *cfg);
   /* For ordinal N-way classes, selected=0 means Off and positive
    * values select a 1-based input/output. A/B In and A/B Out use an
    * explicit class-specific convention: selected=0..1000 encodes
    * normalized CV 0.000..1.000 (0 means A, not Off); the module owns
    * Schmitt hysteresis (0.4/0.6), 5ms crossfade and saved fade position.
    * The host always preserves the graph IDs and control wiring.
    * Null inputs are disconnected. output_active_mask names live output
    * pins; never publish inactive pins as live PCM. No allocations,
    * locks, graph callbacks or module loads inside process(). */
   bool (*process)(void *instance,
                   const float *const *inputs,uint32_t input_count,
                   float *const *outputs,uint32_t output_count,
                   size_t frames,unsigned selected,
                   uint32_t *output_active_mask);
   bool (*save_state)(const void *instance,rr_block_plugin_state_v1_t *state);
   bool (*load_state)(void *instance,const rr_block_plugin_state_v1_t *state);
   void (*destroy)(void *instance);
   bool (*can_unload)(void);
   void (*shutdown)(void);
} rrpb_pcm_multiport_api_v1_t;
typedef const rrpb_pcm_multiport_api_v1_t *
   (*rrpb_pcm_multiport_entry_v1_fn)(uint32_t version);
#endif
