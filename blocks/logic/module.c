/* SPDX-License-Identifier: MIT */
#include <rrpb/abi.h>
#include <rrpb/control.h>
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
