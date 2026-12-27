// SPDX-License-Identifier: GPL-2.0-only
/* GPL-licensed generator engine from librustyrig, now separately packaged.
 * No host threads, GTK/TUI, graph routes or PTT decisions live in the DSO. */
#include <rrpb/abi.h>
#include <rrpb/generator.h>
#include "audio.test-generators.h"
#include <stdlib.h>
#include <string.h>
#ifndef RRPB_GENERATION
#error "RRPB_GENERATION required"
#endif
#ifndef RRPB_SOURCE_REVISION
#define RRPB_SOURCE_REVISION "unknown"
#endif
static const char *const ids[] = {
    "rr-core:generator/sine",
    "rr-core:generator/two-tone",
    "rr-core:generator/sweep",
    "rr-core:generator/white",
    "rr-core:generator/pink",
    "rr-core:generator/silence"
};
static const rrpb_block_descriptor blocks[] = {
    {"rr-core:generator/sine","Sine Wave","Generators",1},
    {"rr-core:generator/two-tone","Two Tone","Generators",1},
    {"rr-core:generator/sweep","Frequency Sweep","Generators",1},
    {"rr-core:generator/white","White Noise","Generators",1},
    {"rr-core:generator/pink","Pink Noise","Generators",1},
    {"rr-core:generator/silence","Silence","Generators",1}
};
static int kind(const char *id) {
    if(!id)return -1;
    for(unsigned i=0;i<sizeof(ids)/sizeof(ids[0]);i++)
        if(!strcmp(ids[i],id))return (int)i;
    return -1;
}
static bool supports(const char *id) {return kind(id)>=0;}
static void *create(const char *id,uint32_t rate,uint32_t channels,uint32_t seed) {
    int k=kind(id);
    if(k<0)return NULL;
    rr_testgen_t *g=calloc(1,sizeof(*g));
    if(!g)return NULL;
    if(!rr_testgen_init(g,(rr_testgen_kind_t)k,rate,channels)){
        free(g);return NULL;
    }
    if(seed)g->random_state^=seed;
    return g;
}
static bool configure(void *ctx,double level,double freq,double second,
                      double end,double seconds) {
    return rr_testgen_configure(ctx,level,freq,second,end,seconds);
}
static bool render(void *ctx,int16_t *out,size_t frames) {
    if(!ctx || !out || frames>48000)return false;
    return rr_testgen_render(ctx,out,frames);
}
static bool save(const void *ctx,rr_block_plugin_state_v1_t *state) {
    if(!ctx || !state || !state->bytes || state->capacity<sizeof(rr_testgen_t))
        return false;
    memcpy(state->bytes,ctx,sizeof(rr_testgen_t));
    state->format_version=1;
    state->length=sizeof(rr_testgen_t);
    return true;
}
static bool restore(void *ctx,const rr_block_plugin_state_v1_t *state) {
    if(!ctx || !state || !state->bytes || state->format_version!=1 ||
       state->length!=sizeof(rr_testgen_t))return false;
    rr_testgen_t *g=ctx;
    const rr_testgen_t *old=(const void *)state->bytes;
    if(g->kind!=old->kind || g->rate!=old->rate ||
       g->channels!=old->channels || !isfinite(old->phase) ||
       !isfinite(old->phase2) || !isfinite(old->sweep_position) ||
       !isfinite(old->level) || old->level<0 || old->level>1)
        return false;
    *g=*old;
    return true;
}
static const rrpb_generator_api_v1 api={
    .size=sizeof(api),.abi_version=RRPB_GENERATOR_ABI_VERSION,
    .provider_id="rrpb.generators",.create=create,.configure=configure,
    .render=render,.save_state=save,.load_state=restore,
    .destroy=free,.supports=supports
};
RRPB_EXPORT const rrpb_generator_api_v1 *rrpb_generator_entry_v1(uint32_t v) {
    return v==RRPB_GENERATOR_ABI_VERSION ? &api : NULL;
}
static const rrpb_module_descriptor descriptor={
    .size=sizeof(descriptor),.abi_version=RRPB_MODULE_ABI_VERSION,
    .abi_fingerprint=RRPB_MODULE_ABI_FINGERPRINT,
    .module_id="rrpb.generators",.generation=RRPB_GENERATION,
    .source_revision=RRPB_SOURCE_REVISION,
    .blocks=blocks,.block_count=sizeof(blocks)/sizeof(blocks[0])
};
RRPB_EXPORT const rrpb_module_descriptor *rrpb_module_query(void) {
    return &descriptor;
}
