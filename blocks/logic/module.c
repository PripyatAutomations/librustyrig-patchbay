/* SPDX-License-Identifier: MIT */
#include <rrpb/abi.h>
#include <rrpb/control.h>
#include <rrpb/logic.signal.h>
#include <math.h>
#include <string.h>
#ifndef RRPB_GENERATION
#error "Define RRPB_GENERATION as an immutable YYYYMMDDNN value"
#endif
#ifndef RRPB_SOURCE_REVISION
#define RRPB_SOURCE_REVISION "unknown"
#endif
static const rrpb_block_descriptor blocks[] = {
    { "gate:AND", "AND", "Logic", 1 },
    { "gate:OR", "OR", "Logic", 1 },
    { "gate:XOR", "XOR", "Logic", 1 },
    { "gate:NOT", "NOT", "Logic", 1 },
    { "gate:NAND", "NAND", "Logic", 1 },
    { "gate:NOR", "NOR", "Logic", 1 },
    { "gate:XNOR", "XNOR", "Logic", 1 },
    { "true", "TRUE", "Constants", 1 },
    { "false", "FALSE", "Constants", 1 }
};
/* CV operations intentionally run without allocating or using GTK.
 * The normalized 0..10 V domain supports analog NOT inversion as well
 * as thresholded Boolean gates (>= 5 V is true).
 */
static const char *const pair[] = {"in_a", "in_b"};
static const char *const unary[] = {"in_a"};
static const rrpb_control_class_v1 controls[] = {
    {"gate:AND",pair,2,"out_a"}, {"gate:OR",pair,2,"OUT"},
    {"gate:XOR",pair,2,"OUT"}, {"gate:NOT",unary,1,"out_a"},
    {"gate:NAND",pair,2,"OUT"}, {"gate:NOR",pair,2,"OUT"},
    {"gate:XNOR",pair,2,"OUT"}, {"true",NULL,0,"out_a"},
    {"false",NULL,0,"OUT"}
};
static bool logic_evaluate(const char *id, const double *v,
                           uint32_t count, double *out) {
    if (!id || !out) return false;
    unsigned k;
    for (k=0; k<sizeof(controls)/sizeof(controls[0]); k++)
        if (!strcmp(controls[k].type_id,id)) break;
    /* The shared host graph allows 2..32 inputs on Boolean gates.
     * The descriptor records the two stable base pins; additional inputs
     * use the host's canonical in_c..in_af names and are serialized by
     * the graph, not allocated or renamed by this module. */
    if (k==sizeof(controls)/sizeof(controls[0]) ||
        (k==3 ? count!=1 :
         k>=7 ? count!=0 : count<2 || count>32) ||
        (count && !v))
        return false;
    for (uint32_t n=0; n<count; n++)
        if (!isfinite(v[n])) return false;
    if (k==7 || k==8) { *out=k==7 ? 10. : 0.; return true; }
    if (k==3) {
        double x=fmax(0.,fmin(10.,v[0]));
        *out=10.-x;
        return true;
    }
    /* Truth reductions agree with the 2-input behavior for any arity.
     * XOR/XNOR are parity operations, not "exactly one is high". */
    bool all=true, any=false, parity=false;
    for(uint32_t i=0;i<count;i++) {
        const bool high=v[i]>=5.;
        all=all && high;
        any=any || high;
        parity=parity != high;
    }
    bool result=false;
    switch(k) {
    case 0: result=all; break;
    case 1: result=any; break;
    case 2: result=parity; break;
    case 4: result=!all; break;
    case 5: result=!any; break;
    case 6: result=!parity; break;
    default: return false;
    }
    *out=result ? 10. : 0.;
    return true;
}
/* A signal-carrying gate has one data input and 1..32 Boolean/CV
 * conditions. Control input values use the same threshold and parity
 * semantics as the existing Boolean-only gate implementation. */
static bool signal_condition(const char *id, const double *v,
                             uint32_t count, bool *enabled) {
    if (!id || !v || !enabled || !count || count>32) return false;
    unsigned k;
    for (k=0;k<7;k++)
        if (!strcmp(controls[k].type_id,id)) break;
    if (k==7 || (k==3 && count!=1)) return false;
    bool all=true,any=false,parity=false;
    for(uint32_t i=0;i<count;i++) {
        if (!isfinite(v[i])) return false;
        bool high=v[i]>=5.;
        all=all && high;
        any=any || high;
        parity=parity != high;
    }
    switch(k) {
    case 0: *enabled=all; break;
    case 1: *enabled=any; break;
    case 2: *enabled=parity; break;
    case 3: *enabled=!any; break;
    case 4: *enabled=!all; break;
    case 5: *enabled=!any; break;
    case 6: *enabled=!parity; break;
    default: return false;
    }
    return true;
}
static bool signal_process(const char *gate_type, const double *conditions,
                           uint32_t count, const rrpb_logic_signal_input *in,
                           rrpb_logic_signal_output *out) {
    if (!in || !out || !out->data || !in->valid ||
        (in->bytes && !in->data)) return false;
    out->valid=false;
    out->bytes=0;
    bool enabled=false;
    /* Missing/NaN controls are failures, NOT false inputs: an inverted
     * gate must never become enabled from missing control data. */
    if (!signal_condition(gate_type,conditions,count,&enabled)) return false;
    if (in->type==RRPB_LOGIC_PCM_F32 || in->type==RRPB_LOGIC_IQ_F32) {
        if (!in->channels || in->channels>32 ||
            (in->type==RRPB_LOGIC_IQ_F32 && in->channels!=2) ||
            in->frames>SIZE_MAX/sizeof(float)/in->channels) return false;
        size_t bytes=(size_t)in->frames*in->channels*sizeof(float);
        if (in->bytes!=bytes || out->capacity<bytes) return false;
        if (bytes) {
            if (enabled) memmove(out->data,in->data,bytes);
            else memset(out->data,0,bytes);
        }
        out->valid=true;
        out->bytes=bytes;
        return true;
    }
    if (in->type!=RRPB_LOGIC_EVENT && in->type!=RRPB_LOGIC_NUMBER)
        return false;
    if (enabled) {
        if (out->capacity<in->bytes) return false;
        if (in->bytes) memmove(out->data,in->data,in->bytes);
        out->valid=true;
        out->bytes=in->bytes;
    }
    return true;
}
/* Stateful per-frame ramp: conditions are sampled once per buffer while
 * data is processed at stream rate. No allocations, locks or new workers.
 * A first disabled buffer starts muted instead of leaking a click. */
static bool signal_process_smooth(const char *kind,const double *controls,
                                  uint32_t control_count,
                                  const rrpb_logic_signal_input *in,
                                  rrpb_logic_signal_output *out,
                                  rrpb_logic_signal_ramp *ramp,
                                  uint32_t fade_frames) {
    if (!ramp) return false;
    if (!in || !out) return false;
    if (in->type!=RRPB_LOGIC_PCM_F32 &&
        in->type!=RRPB_LOGIC_IQ_F32)
        return signal_process(kind,controls,control_count,in,out);
    if (!out->data || !in->valid || !in->data || !in->channels ||
        in->channels>32 ||
        (in->type==RRPB_LOGIC_IQ_F32 && in->channels!=2) ||
        in->frames>SIZE_MAX/sizeof(float)/in->channels)
        return false;
    const size_t bytes=(size_t)in->frames*in->channels*sizeof(float);
    out->bytes=0;
    out->valid=false;
    if (in->bytes!=bytes || out->capacity<bytes) return false;
    bool enabled=false;
    /* On lost/unavailable controls stay fail-closed; do not interpret
     * missing control data as LOW to flip NAND, NOR or NOT open. */
    if (!signal_condition(kind,controls,control_count,&enabled))
        enabled=false;
    const float target=enabled ? 1.f : 0.f;
    float gain=ramp->initialized ? ramp->gain : target;
    if (!isfinite(gain) || gain<0.f || gain>1.f) gain=0.f;
    const float step=fade_frames ? 1.f/(float)fade_frames : 1.f;
    /* byte-level memmove is only valid for exact unity, and zero is
     * intentional continuous PCM, not a disconnected graph edge. */
    const float *src=in->data;
    float *dst=out->data;
    for (uint32_t frame=0;frame<in->frames;frame++) {
        if (gain<target) gain=fminf(target,gain+step);
        else if (gain>target) gain=fmaxf(target,gain-step);
        for(uint32_t ch=0;ch<in->channels;ch++) {
            const size_t index=(size_t)frame*in->channels+ch;
            dst[index]=src[index]*gain;
        }
    }
    ramp->gain=gain;
    ramp->initialized=true;
    out->bytes=bytes;
    out->valid=true;
    return true;
}
static const rrpb_logic_signal_api_v1 signal_api={
    .size=sizeof(rrpb_logic_signal_api_v1),
    .abi_version=RRPB_LOGIC_SIGNAL_ABI_VERSION,
    .process=signal_process,
    .process_smooth=signal_process_smooth
};
RRPB_EXPORT const rrpb_logic_signal_api_v1 *
rrpb_logic_signal_entry_v1(uint32_t version) {
    return version==RRPB_LOGIC_SIGNAL_ABI_VERSION ? &signal_api : NULL;
}

static const rrpb_control_api_v1 control_api = {
    .size=sizeof(rrpb_control_api_v1),
    .abi_version=RRPB_CONTROL_ABI_VERSION,
    .provider_id="rrpb.logic",
    .classes=controls,
    .class_count=sizeof(controls)/sizeof(controls[0]),
    .evaluate=logic_evaluate
};
RRPB_EXPORT const rrpb_control_api_v1 *rrpb_control_entry_v1(uint32_t version) {
    return version==RRPB_CONTROL_ABI_VERSION ? &control_api : NULL;
}

static const rrpb_module_descriptor descriptor = {
    .size = sizeof(rrpb_module_descriptor),
    .abi_version = RRPB_MODULE_ABI_VERSION,
    .abi_fingerprint = RRPB_MODULE_ABI_FINGERPRINT,
    .module_id = "rrpb.logic",
    .generation = RRPB_GENERATION,
    .source_revision = RRPB_SOURCE_REVISION,
    .blocks = blocks,
    .block_count = sizeof(blocks) / sizeof(blocks[0])
};
RRPB_EXPORT const rrpb_module_descriptor *rrpb_module_query(void) {
    return &descriptor;
}
