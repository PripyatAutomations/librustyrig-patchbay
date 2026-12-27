/* SPDX-License-Identifier: MIT */
#include <rrpb/meters.h>
#include <math.h>
#include <string.h>
#ifndef RRPB_GENERATION
#error "RRPB_GENERATION must be set"
#endif
#ifndef RRPB_SOURCE_REVISION
#define RRPB_SOURCE_REVISION "unknown"
#endif
static bool cv(double v, bool connected, rrpb_meter_sample_v1 *out) {
    if (!out || out->size != sizeof(*out)) return false;
    rrpb_meter_sample_v1 next={.size=sizeof(*out)};
    if (connected && isfinite(v)) {
        next.valid=true;
        next.volts=v;
        next.peak=fabs(v);
        next.rms=fabs(v);
    }
    *out=next;
    return true;
}
static bool pcm(const float *in, size_t frames, bool connected,
                rrpb_meter_sample_v1 *out) {
    if (!out || out->size != sizeof(*out) || (connected && frames && !in))
        return false;
    rrpb_meter_sample_v1 next={.size=sizeof(*out)};
    if (!connected || !frames) { *out=next; return true; }
    double peak=0, mean=0;
    for (size_t i=0; i<frames; ++i) {
        if (!isfinite(in[i])) { *out=next; return true; }
        double a=fabs((double)in[i]);
        if (a>peak) peak=a;
        /* Online mean of squares avoids overflowing the sum for long runs. */
        double square=(double)in[i]*(double)in[i];
        mean+=(square-mean)/(double)(i+1);
    }
    next.valid=true;
    next.volts=peak*10.;
    next.peak=peak*10.;
    next.rms=sqrt(mean)*10.;
    next.frames=frames;
    *out=next;
    return true;
}
static bool pcm_s16(const int16_t *in, size_t frames,
                    unsigned channels, unsigned channel, bool connected,
                    rrpb_meter_sample_v1 *out) {
    if (!out || out->size != sizeof(*out) || !channels ||
        channel>=channels || (connected && frames && !in))
        return false;
    rrpb_meter_sample_v1 next={.size=sizeof(*out)};
    if (!connected || !frames) { *out=next; return true; }
    unsigned peak=0;
    double mean=0;
    for (size_t i=0;i<frames;i++) {
        int32_t v=in[i*(size_t)channels+channel];
        unsigned mag=(unsigned)(v<0 ? -v : v);
        if (mag>peak)peak=mag;
        double normalized=(double)v/32768.;
        double square=normalized*normalized;
        mean+=(square-mean)/(double)(i+1);
    }
    next.valid=true;
    next.volts=10.*(double)peak/32768.;
    next.peak=next.volts;
    next.rms=10.*sqrt(mean);
    next.frames=frames;
    *out=next;
    return true;
}
static const rrpb_meter_api_v1 api={
    .size=sizeof(api),.abi_version=RRPB_METER_ABI_VERSION,
    .provider_id="rrpb.meters",.cv=cv,.pcm=pcm,.pcm_s16=pcm_s16
};
RRPB_EXPORT const rrpb_meter_api_v1 *rrpb_meter_entry_v1(uint32_t v) {
    return v==RRPB_METER_ABI_VERSION ? &api : NULL;
}
static const rrpb_block_descriptor blocks[]={
    {"meter:voltage","Voltmeter","Indicators",1},
    {"meter:led-bar","LED Bar Graph","Indicators",1}
};
static const rrpb_module_descriptor descriptor={
    .size=sizeof(descriptor),.abi_version=RRPB_MODULE_ABI_VERSION,
    .abi_fingerprint=RRPB_MODULE_ABI_FINGERPRINT,
    .module_id="rrpb.meters",.generation=RRPB_GENERATION,
    .source_revision=RRPB_SOURCE_REVISION,
    .blocks=blocks,.block_count=sizeof(blocks)/sizeof(blocks[0])
};
RRPB_EXPORT const rrpb_module_descriptor *rrpb_module_query(void) {
    return &descriptor;
}
