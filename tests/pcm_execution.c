/* SPDX-License-Identifier: GPL-2.0-only */
#include <rrpb/loader.h>
#include <assert.h>
#include <stdio.h>

int main(int argc, char **argv) {
   assert(argc == 3);
   rrpb_registry *registry = rrpb_registry_new(NULL);
   assert(registry);
   assert(rrpb_registry_load(registry, argv[1], NULL));
   assert(rrpb_registry_load(registry, argv[2], NULL));
   const char *limiter = "rr-core:audio/limiter";
   const char *switcher = "rr-core:audio/output-switch-1x8";
   rrpb_lease *pcm = rrpb_registry_acquire(registry, limiter);
   rrpb_lease *multi = rrpb_registry_acquire(registry, switcher);
   assert(pcm && multi);
   const rr_block_plugin_api_v1_t *api = rrpb_lease_runtime(pcm);
   const rrpb_pcm_multiport_api_v1_t *sw = rrpb_lease_multiport(multi);
   assert(api && sw);
   const rr_block_plugin_instance_v1_t cfg = {"test.pcm", 48000, 1};
   void *p = api->create(limiter, &cfg);
   void *m = sw->create(switcher, &cfg);
   assert(p && m);
   float in[960] = {0}, out[960] = {0};
   in[0] = .25f;
   const rrpb_pcm_property props[] = {{"limiter_mode", 0}, {"ceiling_db", -6}};
   assert(rrpb_pcm_process(pcm, p, in, out, 960, 0.f, props, 2));
   assert(!rrpb_pcm_process(NULL, p, in, out, 960, 0.f, props, 2));
   assert(!rrpb_pcm_process(pcm, NULL, in, out, 960, 0.f, props, 2));
   assert(!rrpb_pcm_process(multi, m, in, out, 960, 0.f, props, 2));
   assert(!rrpb_pcm_process(pcm, p, in, out, 961, 0.f, props, 2));
   assert(!rrpb_pcm_process(pcm, p, in, out, 960, 0.f, NULL, 2));
   const rrpb_pcm_property invalid[] = {{NULL, 0}};
   assert(!rrpb_pcm_process(pcm, p, in, out, 960, 0.f, invalid, 1));
   const float *inputs[] = {in};
   float *outputs[8] = {NULL, NULL, out};
   uint32_t active = UINT32_MAX;
   assert(rrpb_multiport_process(multi, m, inputs, 1, outputs, 8, 960, 3, &active));
   assert(active == 4 && out[0] == in[0]);
   assert(!rrpb_multiport_process(NULL, m, inputs, 1, outputs, 8, 960, 3, &active));
   assert(active == 0);
   active = UINT32_MAX;
   assert(!rrpb_multiport_process(pcm, p, inputs, 1, outputs, 8, 960, 3, &active));
   assert(active == 0);
   active = UINT32_MAX;
   assert(!rrpb_multiport_process(multi, m, inputs, 1, outputs, 8, 960, 9, &active));
   assert(active == 0);
   active = UINT32_MAX;
   assert(!rrpb_multiport_process(multi, m, inputs, 1, outputs, 8, 961, 3, &active));
   assert(active == 0);
   assert(rrpb_multiport_process(multi, m, inputs, 1, outputs, 8, 960, 0, &active));
   assert(active == 0);
   sw->destroy(m);
   api->destroy(p);
   rrpb_lease_release(multi);
   rrpb_lease_release(pcm);
   rrpb_registry_free(registry);
   puts("PASS: shared leased PCM dispatch and fail-closed sparse multiport");
   return 0;
}
