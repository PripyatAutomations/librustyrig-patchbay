/* SPDX-License-Identifier: GPL-2.0-only */
#include <rrpb/loader.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

struct rrpb_radio_processor {
   rrpb_lease *lease;
   const rrpb_radio_dsp_api *api;
   void *instance;
   rrpb_radio_config cfg;
   char *id;
   bool faulted, discontinuity;
};

static bool format_matches(rrpb_radio_format fmt, rrpb_radio_signal signal,
                           uint32_t min, uint32_t max) {
   return fmt.signal == signal && fmt.rate_hz >= min && fmt.rate_hz <= max;
}

rrpb_radio_processor *rrpb_radio_processor_create(rrpb_registry *registry,
    const char *type_id, const rrpb_radio_config *cfg) {
   if (!registry || !type_id || !cfg || !cfg->instance_id ||
       !*cfg->instance_id || !cfg->max_input_frames || !cfg->max_output_frames ||
       cfg->max_input_frames > RRPB_RADIO_DSP_MAX_FRAMES ||
       cfg->max_output_frames > RRPB_RADIO_DSP_MAX_FRAMES) return NULL;
   rrpb_lease *lease = rrpb_registry_acquire(registry, type_id);
   if (!lease) return NULL;
   const rrpb_radio_class *k = rrpb_lease_radio_class(lease);
   const rrpb_radio_dsp_api *api = rrpb_lease_radio_dsp(lease);
   if (!k || !api ||
       !format_matches(cfg->input, k->input_signal, k->input_rate_min, k->input_rate_max) ||
       !format_matches(cfg->output, k->output_signal, k->output_rate_min, k->output_rate_max)) {
      rrpb_lease_release(lease);
      return NULL;
   }
   rrpb_radio_processor *p = calloc(1, sizeof(*p));
   if (!p) { rrpb_lease_release(lease); return NULL; }
   p->lease = lease;
   p->api = api;
   p->cfg = *cfg;
   size_t len = strlen(cfg->instance_id) + 1;
   p->id = malloc(len);
   if (!p->id) { rrpb_radio_processor_destroy(p); return NULL; }
   memcpy(p->id, cfg->instance_id, len);
   p->cfg.instance_id = p->id;
   p->instance = api->create(type_id, &p->cfg);
   if (!p->instance) { rrpb_radio_processor_destroy(p); return NULL; }
   p->discontinuity = true;
   return p;
}

static bool overlap(const float *a, size_t na, const float *b, size_t nb) {
   uintptr_t x = (uintptr_t)a, y = (uintptr_t)b;
   return x <= y ? y-x < na : x-y < nb;
}

bool rrpb_radio_processor_process(rrpb_radio_processor *p,
    const rrpb_radio_input *in, rrpb_radio_output *out) {
   if (!out) { if (p) p->faulted = true; return false; }
   out->frames = 0;
   out->discontinuity = true;
   if (!p || p->faulted) return false;
   if (!in || !in->samples || !out->samples || !in->frames ||
       in->frames > p->cfg.max_input_frames || !out->capacity ||
       out->capacity > p->cfg.max_output_frames ||
       overlap(in->samples, (size_t)in->frames * sizeof(float) *
               (p->cfg.input.signal == RRPB_RADIO_IQ ? 2u : 1u),
               out->samples, (size_t)out->capacity * sizeof(float) *
               (p->cfg.output.signal == RRPB_RADIO_IQ ? 2u : 1u))) {
      p->faulted = true;
      return false;
   }
   rrpb_radio_input input = *in;
   input.discontinuity |= p->discontinuity;
   rrpb_radio_output result = *out;
   result.discontinuity = false;
   if (!p->api->process(p->instance, &input, &result) ||
       result.samples != out->samples || result.capacity != out->capacity ||
       result.frames > out->capacity) {
      p->faulted = true;
      return false;
   }
   out->frames = result.frames;
   out->discontinuity = result.discontinuity || input.discontinuity;
   p->discontinuity = out->discontinuity && !out->frames;
   return true;
}

bool rrpb_radio_processor_set_number(rrpb_radio_processor *p,
    const char *key, double value) {
   return p && !p->faulted && key && *key && isfinite(value) &&
          p->api->set_number(p->instance, key, value);
}

bool rrpb_radio_processor_reset(rrpb_radio_processor *p) {
   if (!p) return false;
   p->faulted = !p->api->reset(p->instance);
   p->discontinuity = true;
   return !p->faulted;
}

bool rrpb_radio_processor_faulted(const rrpb_radio_processor *p) {
   return !p || p->faulted;
}

void rrpb_radio_processor_destroy(rrpb_radio_processor *p) {
   if (!p) return;
   if (p->instance) p->api->destroy(p->instance);
   rrpb_lease_release(p->lease);
   free(p->id);
   free(p);
}
