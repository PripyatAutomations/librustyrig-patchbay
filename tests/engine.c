/* SPDX-License-Identifier: GPL-2.0-only */
#include <rrpb/loader.h>
#include <rrpb/engine.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <glib/gstdio.h>

int main(int argc, char **argv) {
   assert(argc == 2);
   if (!strcmp(argv[1], "--missing")) {
      GError *error = NULL;
      char *empty = g_dir_make_tmp("rrpb-empty-XXXXXX", &error);
      assert(empty && !error);
      assert(!rrpb_engine_default(empty));
      assert(!rrpb_engine_default(empty));
      assert(g_rmdir(empty) == 0);
      g_free(empty);
      puts("PASS: no built-in native engine without a module");
      return 0;
   }
   rrpb_registry *r = rrpb_registry_new(NULL);
   assert(r && rrpb_registry_load(r, argv[1], NULL));
   rrpb_lease *lease = rrpb_registry_acquire(r, "rr-core:audio/mixer.mono");
   assert(lease && (rrpb_lease_capabilities(lease) & RRPB_CAP_ENGINE));
   const rrpb_engine_api_v1 *a = rrpb_lease_engine(lease);
   assert(a && a->abi_version == RRPB_ENGINE_ABI_VERSION);
   rr_audio_engine_t *mix = a->rr_audio_engine_new_rate(44100, NULL, NULL);
   assert(mix && a->rr_audio_engine_sample_rate(mix) == 44100);
   const rr_pcm_stream_format_t fmt = {16000, 1, RR_PCM_S16LE};
   assert(a->rr_audio_engine_add_stream_format(mix, "test.source", &fmt));
   int16_t pcm[320] = {0};
   assert(a->rr_audio_engine_push_pcm(mix, "test.source", pcm, 320));
   rr_audio_stream_status_t status = {0};
   assert(a->rr_audio_engine_stream_status(mix, "test.source", &status));
   assert(status.resampling && status.mixer_rate_hz == 44100);
   a->rr_audio_engine_free(mix);
   rr_pcm_resampler_t *src = a->rr_pcm_resampler_new(16000, 48000);
   assert(src);
   int16_t stereo[640] = {0}, output[2048] = {0};
   size_t n = 0, tail = 0;
   assert(a->rr_pcm_resampler_output_bound(src, 320) <= 1024);
   assert(a->rr_pcm_resampler_process(src, stereo, 320, output, 1024, &n));
   assert(a->rr_pcm_resampler_finish(src, output, 1024, &tail));
   assert(n + tail == 960);
   a->rr_pcm_resampler_free(src);
   rrpb_lease_release(lease);
   rrpb_registry_free(r);
   char *directory = g_path_get_dirname(argv[1]);
   char *absolute = g_canonicalize_filename(directory, NULL);
   const rrpb_engine_api_v1 *shared = rrpb_engine_default(absolute);
   assert(shared && shared == rrpb_engine_default(absolute));
   rr_audio_engine_t *default_mix = shared->rr_audio_engine_new(NULL, NULL);
   assert(default_mix);
   shared->rr_audio_engine_free(default_mix);
   g_free(absolute);
   g_free(directory);
   puts("PASS: loadable native PCM mixer and streaming FIR");
   return 0;
}
