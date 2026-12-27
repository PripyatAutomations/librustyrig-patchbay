// SPDX-License-Identifier: GPL-2.0-only
/* Native filters, independent of GTK, rrclient, rrserver and fwdsp. */
#include <rrpb/abi.h>
#include <rrpb/block.runtime.h>
#include <rrpb/audio.processors.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifndef RRPB_GENERATION
#error "RRPB_GENERATION required"
#endif
#ifndef RRPB_SOURCE_REVISION
#define RRPB_SOURCE_REVISION "unknown"
#endif

typedef struct {
    rr_audio_filter_t filter;
    rr_audio_filter_kind_t kind;
    unsigned rate, channels;
    double hz, q;
} filter_instance;

static const rr_block_plugin_port_v1_t ports[] = {
    {"input.pcm", RR_BLOCK_PLUGIN_PCM_F32, false, 1},
    {"output.pcm", RR_BLOCK_PLUGIN_PCM_F32, true, 1},
    {"control.frequency_hz", RR_BLOCK_PLUGIN_NUMBER, false, 1},
    {"control.q", RR_BLOCK_PLUGIN_NUMBER, false, 1}
};
static const rr_block_plugin_class_v1_t classes[] = {
    {"rr-core:filter/low-pass", "Low-pass Filter", ports, 4, 16000, 48000},
    {"rr-core:filter/band-pass", "Band-pass Filter", ports, 4, 16000, 48000},
    {"rr-core:filter/high-pass", "High-pass Filter", ports, 4, 16000, 48000}
};
static const rrpb_block_descriptor catalog[] = {
    {"rr-core:filter/low-pass", "Low-pass Filter", "Filters", 1},
    {"rr-core:filter/band-pass", "Band-pass Filter", "Filters", 1},
    {"rr-core:filter/high-pass", "High-pass Filter", "Filters", 1}
};

static bool kind_from_id(const char *type, rr_audio_filter_kind_t *out) {
    if (!type) return false;
    for (unsigned i = 0; i < 3; ++i) {
        if (!strcmp(type, classes[i].type_id)) {
            *out = (rr_audio_filter_kind_t)i;
            return true;
        }
    }
    return false;
}
static void *create(const char *type, const rr_block_plugin_instance_v1_t *cfg) {
    rr_audio_filter_kind_t kind;
    if (!cfg || !cfg->instance_id || !kind_from_id(type, &kind) ||
        cfg->channels != 1 ||
        (cfg->rate != 16000 && cfg->rate != 44100 && cfg->rate != 48000))
        return NULL;
    filter_instance *f = calloc(1, sizeof(*f));
    if (!f) return NULL;
    f->kind = kind;
    f->rate = cfg->rate;
    f->channels = cfg->channels;
    f->hz = 1000.;
    f->q = 0.70710678;
    if (!rr_audio_filter_set(&f->filter, kind, f->rate, f->channels,
                             f->hz, f->q)) {
        free(f);
        return NULL;
    }
    return f;
}
static bool process(void *instance, const float *in, float *out,
                    size_t frames, float control) {
    (void)control; /* Frequency and Q are graph properties, not PCM modulation. */
    filter_instance *f = instance;
    return f && in && out && frames &&
           frames <= RR_BLOCK_PLUGIN_MAX_PROCESS_FRAMES &&
           rr_audio_filter_process(&f->filter, in, out, frames);
}
static bool set_number(void *instance, const char *name, double value) {
    filter_instance *f = instance;
    if (!f || !name || !isfinite(value)) return false;
    /* The graph's existing filter timer clears history after a prolonged
     * input gap. Keep that behavior without destroying/recreating the
     * instance inside a PCM callback. Not a public control pin. */
    if (!strcmp(name, "reset")) {
        if (value != 0.) rr_audio_filter_reset(&f->filter);
        return true;
    }
    double hz = f->hz, q = f->q;
    if (!strcmp(name, "frequency_hz")) hz = value;
    else if (!strcmp(name, "q")) q = value;
    else return false;
    rr_audio_filter_t replacement = f->filter;
    if (!rr_audio_filter_set(&replacement, f->kind, f->rate,
                             f->channels, hz, q)) return false;
    f->hz = hz;
    f->q = q;
    f->filter = replacement;
    return true;
}
static bool get_number(const void *instance, const char *name, double *value) {
    const filter_instance *f = instance;
    if (!f || !name || !value) return false;
    if (!strcmp(name, "frequency_hz")) *value = f->hz;
    else if (!strcmp(name, "q")) *value = f->q;
    else return false;
    return true;
}
static bool save_state(const void *instance, rr_block_plugin_state_v1_t *state) {
    if (!instance || !state || !state->bytes ||
        state->capacity < sizeof(filter_instance)) return false;
    memcpy(state->bytes, instance, sizeof(filter_instance));
    state->length = sizeof(filter_instance);
    state->format_version = 1;
    return true;
}
static bool load_state(void *instance, const rr_block_plugin_state_v1_t *state) {
    filter_instance *f = instance;
    if (!f || !state || !state->bytes || state->format_version != 1 ||
        state->length != sizeof(filter_instance)) return false;
    const filter_instance *old = (const void *)state->bytes;
    if (old->kind != f->kind || old->rate != f->rate ||
        old->channels != f->channels) return false;
    memcpy(f, old, sizeof(*f));
    return true;
}

static const rr_block_plugin_api_v1_t api = {
    .abi_version = RR_BLOCK_PLUGIN_ABI_VERSION,
    .struct_size = sizeof(rr_block_plugin_api_v1_t),
    .provider_id = "rrpb:filters",
    .provider_version = "0.1.0",
    .classes = classes, .class_count = 3,
    .create = create, .process = process,
    .set_number = set_number, .get_number = get_number,
    .save_state = save_state, .load_state = load_state,
    .destroy = free
};
RRPB_EXPORT const rr_block_plugin_api_v1_t *
rr_block_plugin_entry_v1(uint32_t version) {
    return version == RR_BLOCK_PLUGIN_ABI_VERSION ? &api : NULL;
}
static const rrpb_module_descriptor descriptor = {
    .size = sizeof(rrpb_module_descriptor),
    .abi_version = RRPB_MODULE_ABI_VERSION,
    .abi_fingerprint = RRPB_MODULE_ABI_FINGERPRINT,
    .module_id = "rrpb.filters",
    .generation = RRPB_GENERATION,
    .source_revision = RRPB_SOURCE_REVISION,
    .blocks = catalog, .block_count = 3
};
RRPB_EXPORT const rrpb_module_descriptor *rrpb_module_query(void) {
    return &descriptor;
}
