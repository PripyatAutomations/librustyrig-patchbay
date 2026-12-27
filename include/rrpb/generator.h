/* SPDX-License-Identifier: MIT */
#ifndef RRPB_GENERATOR_H
#define RRPB_GENERATOR_H
#include <rrpb/abi.h>
#include <rrpb/block.runtime.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
/* Shared graph-source naming contract for servers and other headless hosts.
 * A source ID is testgen:<kind>:<positive decimal instance number>.
 * This performs metadata parsing only; no generator DSP lives in hosts. */
static inline const char *rrpb_generator_type_from_source(const char *source) {
    static const char *const names[]={
        "sine","two-tone","sweep","white","pink","silence"
    };
    static const char *const types[]={
        "rr-core:generator/sine","rr-core:generator/two-tone",
        "rr-core:generator/sweep","rr-core:generator/white",
        "rr-core:generator/pink","rr-core:generator/silence"
    };
    if(!source || strncmp(source,"testgen:",8))return NULL;
    for(unsigned i=0;i<6;i++){
        const char *part=source+8;
        const size_t n=strlen(names[i]);
        if(strncmp(part,names[i],n) || part[n]!=':')continue;
        const char *id=part+n+1;
        if(!*id || *id=='0')return NULL;
        for(const char *p=id;*p;p++)
            if(*p<'0' || *p>'9')return NULL;
        return types[i];
    }
    return NULL;
}
#define RRPB_GENERATOR_ABI_VERSION 1u
/* Generator instances are module-owned. The host owns sample clocks,
 * wiring, silence policy, PTT and operator controls. Callback render is
 * allocation-free and safe for the PCM worker under a generation lease. */
typedef struct {
    uint32_t size, abi_version;
    const char *provider_id;
    void *(*create)(const char *type_id, uint32_t rate,
                    uint32_t channels, uint32_t seed);
    bool (*configure)(void *instance,double level,double frequency,
                      double second,double sweep_end,double seconds);
    bool (*render)(void *instance,int16_t *out,size_t frames);
    bool (*save_state)(const void *instance,rr_block_plugin_state_v1_t *state);
    bool (*load_state)(void *instance,const rr_block_plugin_state_v1_t *state);
    void (*destroy)(void *instance);
    bool (*supports)(const char *type_id);
} rrpb_generator_api_v1;
typedef const rrpb_generator_api_v1 *(*rrpb_generator_entry_v1_fn)(uint32_t);
RRPB_EXPORT const rrpb_generator_api_v1 *rrpb_generator_entry_v1(uint32_t);
#endif
