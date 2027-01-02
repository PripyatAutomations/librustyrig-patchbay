/* SPDX-License-Identifier: MIT */
#include <rrpb/abi.h>
#include <rrpb/control.h>
#include <rrpb/band.selector.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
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

/* The frequency decoder is independent of band-switch hardware.
 * Only the host may turn these CV outputs into GPIO operations. */
static const char *const band_outputs[]={
    "BAND1", "BAND2", "BAND3", "BAND4",
    "BAND5", "BAND6", "BAND7", "BAND8"
};
static bool band_evaluate(double frequency_hz,
                          const rrpb_band_range_v1 *ranges,
                          uint32_t count, double *out, uint32_t capacity) {
    if (!out || capacity<RRPB_BAND_SELECTOR_OUTPUTS)
        return false;
    for (unsigned i=0;i<RRPB_BAND_SELECTOR_OUTPUTS;i++)
        out[i]=0.;
    if (!ranges || count!=RRPB_BAND_SELECTOR_OUTPUTS ||
        !isfinite(frequency_hz) || frequency_hz<0. ||
        frequency_hz>UINT64_C(1000000000000) ||
        frequency_hz!=floor(frequency_hz))
        return false;

    for (unsigned i=0;i<count;i++) {
        const uint64_t a=ranges[i].start_hz;
        const uint64_t b=ranges[i].stop_hz;
        if (!a && !b)
            continue;
        if (!a || a>=b || b>UINT64_C(1000000000000))
            return false;
        for (unsigned j=0;j<i;j++) {
            if (!ranges[j].start_hz && !ranges[j].stop_hz)
                continue;
            if (a<ranges[j].stop_hz && ranges[j].start_hz<b)
                return false;
        }
    }
    const uint64_t hz=(uint64_t)frequency_hz;
    for (unsigned i=0;i<count;i++) {
        if (ranges[i].start_hz && hz>=ranges[i].start_hz &&
            hz<ranges[i].stop_hz) {
            out[i]=10.;
            break;
        }
    }
    return true;
}
static bool band_evaluate_flexible(double frequency_hz,
                                   const rrpb_band_range_v1 *ranges,
                                   uint32_t count, double *out,
                                   uint32_t capacity) {
    if (!out || !count || count>RRPB_BAND_SELECTOR_MAX_OUTPUTS ||
        capacity<count)
        return false;
    for (uint32_t i=0;i<count;i++)
        out[i]=0.;
    if (!ranges || !isfinite(frequency_hz) || frequency_hz<0. ||
        frequency_hz>UINT64_C(1000000000000) ||
        frequency_hz!=floor(frequency_hz))
        return false;
    for (uint32_t i=0;i<count;i++) {
        const uint64_t start=ranges[i].start_hz;
        const uint64_t stop=ranges[i].stop_hz;
        if (!start || stop<=start || stop>UINT64_C(1000000000000))
            return false;
        for (uint32_t j=0;j<i;j++) {
            if (start<ranges[j].stop_hz &&
                ranges[j].start_hz<stop)
                return false;
        }
    }
    const uint64_t hz=(uint64_t)frequency_hz;
    for (uint32_t i=0;i<count;i++) {
        if (hz>=ranges[i].start_hz && hz<ranges[i].stop_hz) {
            out[i]=10.;
            break;
        }
    }
    return true;
}
static bool band_output_name(uint32_t pin, uint32_t count,
                             char *name, size_t capacity) {
    if (!name || !capacity || !count ||
        count>RRPB_BAND_SELECTOR_MAX_OUTPUTS ||
        pin<1 || pin>count)
        return false;
    int n=snprintf(name,capacity,"BAND%u",pin);
    return n>0 && (size_t)n<capacity;
}
static const rrpb_band_selector_api_v2 band_api_v2={
    .size=sizeof(rrpb_band_selector_api_v2),
    .abi_version=RRPB_BAND_SELECTOR_ABI_VERSION_2,
    .type_id="rr-core:control/band-selector",
    .frequency_input="FREQUENCY",
    .min_outputs=1,
    .max_outputs=RRPB_BAND_SELECTOR_MAX_OUTPUTS,
    .output_name=band_output_name,
    .evaluate=band_evaluate_flexible
};
RRPB_EXPORT const rrpb_band_selector_api_v2 *
rrpb_band_selector_entry_v2(uint32_t version) {
    return version==RRPB_BAND_SELECTOR_ABI_VERSION_2 ?
           &band_api_v2 : NULL;
}

/* v3 exposes editable field metadata and one validated value model.
 * The host keeps the actual settings and decides graph pin lifecycle. */
static bool band_config_validate(const rrpb_band_config_v3 *config) {
    if (!config || !config->band_count ||
        config->band_count>RRPB_BAND_SELECTOR_MAX_OUTPUTS)
        return false;
    for (uint32_t i=0;i<config->band_count;i++) {
        const rrpb_band_setting_v3 *current=&config->bands[i];
        if (!current->low_hz || current->high_hz<=current->low_hz ||
            current->high_hz>UINT64_C(1000000000000) ||
            !memchr(current->label,0,sizeof(current->label)))
            return false;
        for (uint32_t j=0;j<i;j++) {
            const rrpb_band_setting_v3 *prior=&config->bands[j];
            if (current->low_hz<prior->high_hz &&
                prior->low_hz<current->high_hz)
                return false;
        }
    }
    return true;
}
static uint32_t band_property_count(uint32_t count) {
    return count && count<=RRPB_BAND_SELECTOR_MAX_OUTPUTS ?
           1u+count*3u : 0u;
}
static bool band_property_at(uint32_t count,uint32_t index,
                             rrpb_band_property_v3 *out) {
    if (!out || index>=band_property_count(count))
        return false;
    memset(out,0,sizeof(*out));
    if (!index) {
        out->kind=RRPB_BAND_PROPERTY_COUNT;
        snprintf(out->key,sizeof(out->key),"band_count");
        snprintf(out->display_name,sizeof(out->display_name),"Number of bands");
        return true;
    }
    const uint32_t band=(index-1u)/3u+1u;
    const uint32_t field=(index-1u)%3u;
    const char *key=field==0?"low_hz":field==1?"high_hz":"label";
    const char *label=field==0?"Lower cutoff (Hz)":
                      field==1?"Upper cutoff (Hz)":"Label";
    out->kind=field==0?RRPB_BAND_PROPERTY_LOW_HZ:
              field==1?RRPB_BAND_PROPERTY_HIGH_HZ:
              RRPB_BAND_PROPERTY_LABEL;
    out->band=band;
    snprintf(out->key,sizeof(out->key),"band.%u.%s",band,key);
    snprintf(out->display_name,sizeof(out->display_name),
             "Band %u %s",band,label);
    return true;
}
static bool band_config_evaluate(double hz,const rrpb_band_config_v3 *config,
                                 double *out,uint32_t capacity) {
    if (!out || !config || !config->band_count ||
        config->band_count>RRPB_BAND_SELECTOR_MAX_OUTPUTS ||
        capacity<config->band_count)
        return false;
    for (uint32_t i=0;i<config->band_count;i++)
        out[i]=0.;
    if (!band_config_validate(config) || !isfinite(hz) || hz<0. ||
        hz>UINT64_C(1000000000000) || hz!=floor(hz))
        return false;
    const uint64_t frequency=(uint64_t)hz;
    for (uint32_t i=0;i<config->band_count;i++) {
        if (frequency>=config->bands[i].low_hz &&
            frequency<config->bands[i].high_hz) {
            out[i]=10.;
            break;
        }
    }
    return true;
}
static const rrpb_band_selector_api_v3 band_api_v3={
    .size=sizeof(rrpb_band_selector_api_v3),
    .abi_version=RRPB_BAND_SELECTOR_ABI_VERSION_3,
    .type_id="rr-core:control/band-selector",
    .min_bands=1,
    .max_bands=RRPB_BAND_SELECTOR_MAX_OUTPUTS,
    .validate=band_config_validate,
    .property_count=band_property_count,
    .property_at=band_property_at,
    .output_name=band_output_name,
    .evaluate=band_config_evaluate
};
RRPB_EXPORT const rrpb_band_selector_api_v3 *
rrpb_band_selector_entry_v3(uint32_t version) {
    return version==RRPB_BAND_SELECTOR_ABI_VERSION_3 ?
           &band_api_v3 : NULL;
}

static const rrpb_band_selector_api_v1 band_api={
    .size=sizeof(rrpb_band_selector_api_v1),
    .abi_version=RRPB_BAND_SELECTOR_ABI_VERSION,
    .type_id="rr-core:control/band-selector-8",
    .frequency_input="FREQUENCY",
    .outputs=band_outputs,
    .output_count=RRPB_BAND_SELECTOR_OUTPUTS,
    .evaluate=band_evaluate
};
RRPB_EXPORT const rrpb_band_selector_api_v1 *
rrpb_band_selector_entry_v1(uint32_t version) {
    return version==RRPB_BAND_SELECTOR_ABI_VERSION ? &band_api : NULL;
}

static const rrpb_block_descriptor blocks[] = {
    { "switch:ab", "Switch, A/B", "Routing", 1 },
    { "rr-core:control/band-selector-8", "Band Selector (8, legacy)", "Control", 1 },
    { "rr-core:control/band-selector", "Band Selector", "Control", 1 }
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
