/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef RRPB_RADIO_DSP_H
#define RRPB_RADIO_DSP_H
#include <rrpb/abi.h>
/* Native radio DSP contract. Real IF and IQ are deliberately distinct
 * from audio PCM. Rates are negotiated at graph preparation, not inferred
 * from buffer length. All counts are time samples (complex pairs for IQ).
 * No device ownership or TX permission is conferred by this interface. */
#define RRPB_RADIO_DSP_ABI 1u
#define RRPB_RADIO_DSP_MAX_FRAMES 65536u
typedef enum {
   RRPB_RADIO_REAL_IF = 1,
   RRPB_RADIO_IQ = 2,
   RRPB_RADIO_AUDIO = 3
} rrpb_radio_signal;
typedef struct {
   rrpb_radio_signal signal;
   uint32_t rate_hz;
} rrpb_radio_format;
typedef struct {
   const char *instance_id;
   rrpb_radio_format input, output;
   uint32_t max_input_frames, max_output_frames;
} rrpb_radio_config;
typedef struct {
   const float *samples;
   uint32_t frames;
   bool discontinuity;
} rrpb_radio_input;
typedef struct {
   float *samples; /* host allocated: capacity * (IQ ? 2 : 1) floats */
   uint32_t capacity;
   uint32_t frames;
   bool discontinuity;
} rrpb_radio_output;
/* Independent state per instance. Prepare/destroy/property changes occur
 * off the streaming thread, with callbacks quiesced. Process consumes all
 * input on success; output may be zero frames for a buffering algorithm.
 * Failure invalidates output and requires reset before processing resumes.
 * No allocation or unbounded waiting in process. Clock conversion is
 * explicit in the config and never implied by a PCM/IQ connection. */
/* One algorithm per stable class ID. The graph negotiates rates within
 * each range; create() may reject unsupported rate pairs. */
typedef struct {
   const char *type_id;
   const char *input_id, *output_id;
   rrpb_radio_signal input_signal, output_signal;
   uint32_t input_rate_min, input_rate_max;
   uint32_t output_rate_min, output_rate_max;
} rrpb_radio_class;

typedef struct {
   uint32_t size, abi_version;
   const rrpb_radio_class *classes;
   uint32_t class_count;
   void *(*create)(const char *type_id, const rrpb_radio_config *cfg);
   bool (*process)(void *instance, const rrpb_radio_input *in,
                   rrpb_radio_output *out);
   bool (*set_number)(void *instance, const char *key, double value);
   bool (*reset)(void *instance);
   void (*destroy)(void *instance);
} rrpb_radio_dsp_api;
typedef const rrpb_radio_dsp_api *(*rrpb_radio_dsp_entry_fn)(uint32_t version);
#endif
