/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef RRPB_ENGINE_H
#define RRPB_ENGINE_H
#include <rrpb/abi.h>
#include <rrpb/audio.engine.h>

/* Native clocked mixer and streaming FIR provider. This is an additional
 * runtime interface, not a change to the block descriptor ABI. A generation
 * lease must cover every engine, converter and callback created through it.
 * Handles from different generations MUST NOT be mixed or migrated together.
 * The host owns graph identity, wires, PTT policy and worker quiescence.
 * The v1 interface does not yet serialize the complete live worker state. */
#define RRPB_ENGINE_ABI_VERSION 1u
#define RRPB_ENGINE_FUNCTIONS(F, V) \
   F(bool, rr_pcm_stream_format_valid, (const rr_pcm_stream_format_t *format), (format)) \
   F(rr_pcm_resampler_t *, rr_pcm_resampler_new, (unsigned source_rate, unsigned destination_rate), (source_rate, destination_rate)) \
   V(void, rr_pcm_resampler_free, (rr_pcm_resampler_t *resampler), (resampler)) \
   V(void, rr_pcm_resampler_reset, (rr_pcm_resampler_t *resampler), (resampler)) \
   F(size_t, rr_pcm_resampler_output_bound, (const rr_pcm_resampler_t *resampler, size_t source_frames), (resampler, source_frames)) \
   F(bool, rr_pcm_resampler_process, (rr_pcm_resampler_t *resampler, const int16_t *input, size_t frames, int16_t *output, size_t capacity, size_t *produced), (resampler, input, frames, output, capacity, produced)) \
   F(bool, rr_pcm_resampler_finish, (rr_pcm_resampler_t *resampler, int16_t *output, size_t capacity, size_t *produced), (resampler, output, capacity, produced)) \
   F(bool, rr_audio_engine_osc_set, (rr_audio_engine_t *engine, unsigned slot, const rr_audio_osc_config_t *config), (engine, slot, config)) \
   F(bool, rr_audio_engine_osc_get, (rr_audio_engine_t *engine, unsigned slot, rr_audio_osc_config_t *config), (engine, slot, config)) \
   F(bool, rr_audio_engine_osc_render_rate, (rr_audio_engine_t *engine, unsigned slot, uint32_t sample_rate_hz, int16_t *iq, size_t frames), (engine, slot, sample_rate_hz, iq, frames)) \
   F(bool, rr_audio_engine_osc_render_dual, (rr_audio_engine_t *engine, unsigned slot, int16_t *low_iq, int16_t *hq_iq, uint32_t hq_rate_hz), (engine, slot, low_iq, hq_iq, hq_rate_hz)) \
   F(bool, rr_audio_engine_osc_render, (rr_audio_engine_t *engine, unsigned slot, int16_t *iq, size_t frames), (engine, slot, iq, frames)) \
   F(bool, rr_pcm_channel_view_interleaved_s16, (rr_pcm_channel_view_s16_t *out, const int16_t *interleaved, unsigned channels, unsigned channel), (out, interleaved, channels, channel)) \
   F(bool, rr_pcm_channel_copy_s16, (int16_t *output, const rr_pcm_channel_view_s16_t *source, size_t frames), (output, source, frames)) \
   F(bool, rr_pcm_channels_mix_views_s16, (int16_t *output, size_t frames, unsigned output_channels, const rr_pcm_channel_mix_edge_s16_t *edges, size_t edge_count), (output, frames, output_channels, edges, edge_count)) \
   F(bool, rr_audio_channels_mix_s16, (int16_t *output, size_t frames, unsigned sink_channels, const rr_audio_channel_edge_t *edges, size_t edge_count), (output, frames, sink_channels, edges, edge_count)) \
   F(bool, rr_audio_channels_capture_lane_s16, (int16_t *output, const int16_t *stereo, size_t frames, unsigned channel), (output, stereo, frames, channel)) \
   F(bool, rr_pcm_pack_transport_s16, (int16_t *output, const int16_t *stereo, size_t frames, unsigned mask), (output, stereo, frames, mask)) \
   F(rr_audio_engine_t *, rr_audio_engine_new, (rr_audio_output_fn output, void *user), (output, user)) \
   F(rr_audio_engine_t *, rr_audio_engine_new_rate, (uint32_t sample_rate_hz, rr_audio_output_fn output, void *user), (sample_rate_hz, output, user)) \
   F(rr_audio_engine_t *, rr_audio_engine_new_rate_channels, (uint32_t sample_rate_hz, rr_audio_output_channels_fn output, void *user), (sample_rate_hz, output, user)) \
   F(uint32_t, rr_audio_engine_sample_rate, (const rr_audio_engine_t *engine), (engine)) \
   V(void, rr_audio_engine_set_idle_output, (rr_audio_engine_t *engine, bool enabled), (engine, enabled)) \
   V(void, rr_audio_engine_set_pre_gain_tap, (rr_audio_engine_t *engine, rr_audio_output_fn tap, void *user), (engine, tap, user)) \
   F(bool, rr_audio_engine_start, (rr_audio_engine_t *engine), (engine)) \
   V(void, rr_audio_engine_stop, (rr_audio_engine_t *engine), (engine)) \
   V(void, rr_audio_engine_free, (rr_audio_engine_t *engine), (engine)) \
   F(bool, rr_audio_engine_add_stream, (rr_audio_engine_t *engine, const char *id), (engine, id)) \
   F(bool, rr_audio_engine_add_stream_format, (rr_audio_engine_t *engine, const char *id, const rr_pcm_stream_format_t *format), (engine, id, format)) \
   F(bool, rr_audio_engine_jitter_policy, (rr_audio_engine_t *engine, const char *id, unsigned min_blocks, unsigned initial_blocks, unsigned max_blocks), (engine, id, min_blocks, initial_blocks, max_blocks)) \
   F(unsigned, rr_audio_engine_jitter_target_ms, (rr_audio_engine_t *engine, const char *id), (engine, id)) \
   F(bool, rr_audio_engine_replace_stream_format, (rr_audio_engine_t *engine, const char *id, const rr_pcm_stream_format_t *format), (engine, id, format)) \
   F(bool, rr_audio_engine_stream_format, (rr_audio_engine_t *engine, const char *id, rr_pcm_stream_format_t *format), (engine, id, format)) \
   F(bool, rr_audio_engine_stream_status, (rr_audio_engine_t *engine, const char *id, rr_audio_stream_status_t *status), (engine, id, status)) \
   F(bool, rr_audio_engine_stream_voltage, (rr_audio_engine_t *engine, const char *id, unsigned channel, double *volts), (engine, id, channel, volts)) \
   F(bool, rr_audio_engine_stream_probe, (rr_audio_engine_t *engine, const char *id, bool enabled), (engine, id, enabled)) \
   F(bool, rr_audio_engine_mixer_observation, (rr_audio_engine_t *engine, rr_audio_mixer_observation_t *out), (engine, out)) \
   F(size_t, rr_audio_engine_source_health, (rr_audio_engine_t *engine, rr_audio_source_health_t *out, size_t capacity, bool reset), (engine, out, capacity, reset)) \
   F(bool, rr_audio_engine_migrate_streams_formats, (rr_audio_engine_t *from, rr_audio_engine_t *to, const char *const *ids, const rr_pcm_stream_format_t *formats, size_t count), (from, to, ids, formats, count)) \
   F(bool, rr_audio_engine_migrate_streams, (rr_audio_engine_t *from, rr_audio_engine_t *to, const char *const *ids, size_t count), (from, to, ids, count)) \
   V(void, rr_audio_engine_remove_stream, (rr_audio_engine_t *engine, const char *id), (engine, id)) \
   F(bool, rr_audio_engine_push, (rr_audio_engine_t *engine, const char *id, const int16_t *pcm, size_t count), (engine, id, pcm, count)) \
   F(bool, rr_audio_engine_push_pcm, (rr_audio_engine_t *engine, const char *id, const void *interleaved, size_t frames), (engine, id, interleaved, frames)) \
   F(size_t, rr_audio_engine_push_pcm_fanout, (rr_audio_engine_t *const *engines, size_t count, const char *id, const void *interleaved, size_t frames), (engines, count, id, interleaved, frames)) \
   F(bool, rr_audio_engine_stream_mute, (rr_audio_engine_t *engine, const char *id, bool muted), (engine, id, muted)) \
   F(bool, rr_audio_engine_route, (rr_audio_engine_t *engine, const char *id, char route), (engine, id, route)) \
   V(void, rr_audio_engine_gain, (rr_audio_engine_t *engine, unsigned channel, int percent), (engine, channel, percent)) \
   V(void, rr_audio_engine_gains, (rr_audio_engine_t *engine, int left_percent, int right_percent), (engine, left_percent, right_percent)) \
   F(bool, rr_audio_engine_port_gain, (rr_audio_engine_t *engine, bool sink_input, unsigned channel, double db), (engine, sink_input, channel, db)) \
   F(double, rr_audio_engine_port_gain_get, (rr_audio_engine_t *engine, bool sink_input, unsigned channel), (engine, sink_input, channel)) \
   F(bool, rr_audio_engine_input_gain, (rr_audio_engine_t *engine, const char *id, unsigned channel, double db), (engine, id, channel, db)) \
   F(double, rr_audio_engine_input_gain_get, (rr_audio_engine_t *engine, const char *id, unsigned channel), (engine, id, channel)) \
   F(bool, rr_audio_engine_reset_stream, (rr_audio_engine_t *engine, const char *id), (engine, id)) \
   V(void, rr_audio_engine_reset_all, (rr_audio_engine_t *engine), (engine)) \
   F(bool, rr_audio_engine_route_preserve, (rr_audio_engine_t *engine, const char *id, char route), (engine, id, route)) \
   V(void, rr_audio_engine_finish_stream, (rr_audio_engine_t *engine, const char *id), (engine, id)) \
   F(size_t, rr_audio_engine_pending, (rr_audio_engine_t *engine, const char *id), (engine, id)) \
   V(void, rr_audio_engine_stats, (rr_audio_engine_t *engine, rr_audio_engine_stats_t *out, bool reset), (engine, out, reset))

typedef struct rrpb_engine_api_v1 {
   uint32_t abi_version, size;
   const char *provider_id;
#define RRPB_ENGINE_FIELD(ret, name, params, args) ret (*name) params;
   RRPB_ENGINE_FUNCTIONS(RRPB_ENGINE_FIELD, RRPB_ENGINE_FIELD)
#undef RRPB_ENGINE_FIELD
} rrpb_engine_api_v1;
typedef const rrpb_engine_api_v1 *(*rrpb_engine_entry_v1_fn)(uint32_t version);
/* Compatibility dispatcher: select the newest valid engine in the first
 * trusted absolute directory supplied, pin its lease for the process.
 * Call during graph construction, not for the first time in a PCM worker.
 * Missing providers return NULL, with no built-in fallback. Live engine
 * replacement/late activation requires a future quiesced state handoff. */
const rrpb_engine_api_v1 *rrpb_engine_default(const char *directory);
#endif
