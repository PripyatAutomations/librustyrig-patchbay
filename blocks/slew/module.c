/* SPDX-License-Identifier: MIT */
#include <rrpb/slew.h>
#include <math.h>
#include <string.h>
#ifndef RRPB_GENERATION
#error "RRPB_GENERATION must be set"
#endif
#ifndef RRPB_SOURCE_REVISION
#define RRPB_SOURCE_REVISION "unknown"
#endif
static bool valid_config(const rrpb_slew_config_v1 *c) {
    return c && c->size==sizeof(*c) &&
           isfinite(c->rise_ms) && isfinite(c->fall_ms) &&
           c->rise_ms>=0. && c->fall_ms>=0. &&
           c->rise_ms<=86400000. && c->fall_ms<=86400000. &&
           isfinite(c->minimum) && isfinite(c->maximum) &&
           c->minimum>=0. && c->minimum<c->maximum &&
           c->maximum<=10. && isfinite(c->safe_value) &&
           c->safe_value>=c->minimum && c->safe_value<=c->maximum;
}
static void slew_defaults(rrpb_slew_config_v1 *c) {
    if(!c)return;
    *c=(rrpb_slew_config_v1){.size=sizeof(*c),
       .rise_ms=500.,.fall_ms=500.,
       .minimum=0.,.maximum=10.,.safe_value=0.};
}
static bool slew_property_set(rrpb_slew_config_v1 *c,
                              const char *name,double value) {
    if(!c || !name || !isfinite(value) || !valid_config(c))
        return false;
    rrpb_slew_config_v1 next=*c;
    if(!strcmp(name,"rise_ms"))next.rise_ms=value;
    else if(!strcmp(name,"fall_ms"))next.fall_ms=value;
    else if(!strcmp(name,"minimum"))next.minimum=value;
    else if(!strcmp(name,"maximum"))next.maximum=value;
    else if(!strcmp(name,"safe_value"))next.safe_value=value;
    else return false;
    if(!valid_config(&next))return false;
    *c=next;
    return true;
}
static void slew_reset(rrpb_slew_state_v1 *s) {
    if(!s)return;
    memset(s,0,sizeof(*s));
    s->size=sizeof(*s);
}
static bool slew_step(rrpb_slew_state_v1 *s,
                      const rrpb_slew_config_v1 *c,
                      bool input_valid,double target,
                      int64_t now,double *out,bool *valid) {
    if(!s || s->size!=sizeof(*s) || !valid_config(c) ||
       !out || !valid || now<0)
        return false;
    *valid=false;
    *out=c->safe_value;
    if(!input_valid || !isfinite(target)) {
        slew_reset(s);
        return true;
    }
    target=fmin(c->maximum,fmax(c->minimum,target));
    if(!s->initialized) {
        s->initialized=1;
        s->last_ms=now;
        s->output=c->safe_value;
    } else {
        if(!isfinite(s->output) || now<s->last_ms) {
            /* Monotonic rollback/restart: invalidate prior history, never
             * synthesize a large step from a corrupted clock. */
            slew_reset(s);
            return true;
        }
        const double elapsed=(double)(now-s->last_ms);
        const double range=c->maximum-c->minimum;
        const double delta=target-s->output;
        const double period=delta>=0.?c->rise_ms:c->fall_ms;
        /* Cap very large scheduling stalls to 100 ms per actual tick.
         * A paused graph must not resume with an instantaneous CV jump.
         * A deliberately configured zero-duration edge remains immediate. */
        const double step=period==0.?fabs(delta):
                           range*fmin(elapsed,100.)/period;
        if(!isfinite(step))return false;
        s->output+=copysign(fmin(fabs(delta),step),delta);
        s->last_ms=now;
    }
    s->output=fmin(c->maximum,fmax(c->minimum,s->output));
    *out=s->output;
    *valid=true;
    return true;
}
static const rrpb_slew_api_v1 api={
    .size=sizeof(rrpb_slew_api_v1),
    .abi_version=RRPB_SLEW_ABI_VERSION,
    .provider_id="rrpb.slew",
    .type_id=RRPB_SLEW_TYPE,
    .input_port="IN",
    .output_port="OUT",
    .defaults=slew_defaults,
    .property_set=slew_property_set,
    .configure=valid_config,
    .reset=slew_reset,
    .step=slew_step
};
RRPB_EXPORT const rrpb_slew_api_v1 *rrpb_slew_entry_v1(uint32_t version) {
    return version==RRPB_SLEW_ABI_VERSION?&api:NULL;
}
static const rrpb_block_descriptor blocks[]={
    {RRPB_SLEW_TYPE,"Slew Limiter","Controls",1}
};
static const rrpb_module_descriptor descriptor={
    .size=sizeof(rrpb_module_descriptor),
    .abi_version=RRPB_MODULE_ABI_VERSION,
    .abi_fingerprint=RRPB_MODULE_ABI_FINGERPRINT,
    .module_id="rrpb.slew",
    .generation=RRPB_GENERATION,
    .source_revision=RRPB_SOURCE_REVISION,
    .blocks=blocks,
    .block_count=sizeof(blocks)/sizeof(blocks[0])
};
RRPB_EXPORT const rrpb_module_descriptor *rrpb_module_query(void) {
    return &descriptor;
}
