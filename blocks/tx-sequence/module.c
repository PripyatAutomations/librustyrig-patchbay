/* SPDX-License-Identifier: MIT */
#include <rrpb/tx.sequence.h>
#include <limits.h>
#include <string.h>
#ifndef RRPB_GENERATION
#error "RRPB_GENERATION must be set"
#endif
#ifndef RRPB_SOURCE_REVISION
#define RRPB_SOURCE_REVISION "unknown"
#endif

static void defaults(rrpb_tx_sequence_config_v1 *c) {
    if (!c) return;
    *c=(rrpb_tx_sequence_config_v1){
        .size=sizeof(*c),
        .prekey_delay_ms=50,
        .release_delay_ms=100,
        .prepare_timeout_ms=2000,
        .release_timeout_ms=2000,
        .max_tx_ms=180000
    };
}
static bool configure(const rrpb_tx_sequence_config_v1 *c) {
    return c && c->size==sizeof(*c) &&
        c->prekey_delay_ms<=60000 &&
        c->release_delay_ms<=60000 &&
        c->prepare_timeout_ms>=c->prekey_delay_ms &&
        c->prepare_timeout_ms<=60000 &&
        c->release_timeout_ms>=c->release_delay_ms &&
        c->release_timeout_ms<=60000 &&
        c->max_tx_ms>=100 && c->max_tx_ms<=3600000;
}
static bool property_set(rrpb_tx_sequence_config_v1 *c,
                         const char *name,uint32_t value) {
    if (!configure(c) || !name) return false;
    rrpb_tx_sequence_config_v1 next=*c;
    if (!strcmp(name,"prekey_delay_ms")) next.prekey_delay_ms=value;
    else if (!strcmp(name,"release_delay_ms")) next.release_delay_ms=value;
    else if (!strcmp(name,"prepare_timeout_ms")) next.prepare_timeout_ms=value;
    else if (!strcmp(name,"release_timeout_ms")) next.release_timeout_ms=value;
    else if (!strcmp(name,"max_tx_ms")) next.max_tx_ms=value;
    else return false;
    if (!configure(&next)) return false;
    *c=next;
    return true;
}
static void reset(rrpb_tx_sequence_state_v1 *s) {
    if (!s) return;
    memset(s,0,sizeof(*s));
    s->size=sizeof(*s);
    s->phase=RRPB_TX_IDLE;
}
static void fault(rrpb_tx_sequence_state_v1 *s,uint32_t why,int64_t now) {
    s->phase=RRPB_TX_FAULT;
    s->fault=why;
    s->phase_since_ms=now;
}
static uint64_t elapsed(int64_t now,int64_t then) {
    /* Only use after monotonic regression is ruled out. */
    return (uint64_t)now-(uint64_t)then;
}
static bool step(rrpb_tx_sequence_state_v1 *s,
                 const rrpb_tx_sequence_config_v1 *c,
                 const rrpb_tx_sequence_input_v1 *in,int64_t now,
                 rrpb_tx_sequence_output_v1 *out) {
    if (!s || s->size!=sizeof(*s) || !configure(c) || !in ||
        !out || now<0 || s->phase>RRPB_TX_FAULT)
        return false;
    memset(out,0,sizeof(*out));
    if (!s->initialized) {
        s->initialized=1;
        s->phase=RRPB_TX_IDLE;
        s->fault=RRPB_TX_NO_FAULT;
        s->phase_since_ms=now;
        s->last_ms=now;
        /* Never treat a high request at startup/restore as a new edge.
         * The host must first observe valid, released request + RF OFF. */
        if (!in->request_valid || in->request ||
            !in->rf_off_valid || !in->rf_off)
            fault(s,RRPB_TX_LOST_FEEDBACK,now);
    }
    if (now<s->last_ms)
        fault(s,RRPB_TX_CLOCK,now);
    s->last_ms=now;
    const bool safe_off=in->rf_off_valid && in->rf_off;
    const bool allowed=in->permit_valid && in->permit;
    switch(s->phase) {
    case RRPB_TX_IDLE:
        if (in->request_valid && in->request) {
            if (!allowed || !safe_off || !in->ready_valid)
                fault(s,RRPB_TX_INTERLOCK,now);
            else {
                s->phase=RRPB_TX_PREPARE;
                s->phase_since_ms=now;
            }
        }
        break;
    case RRPB_TX_PREPARE:
        if (!in->request_valid || !allowed || !in->ready_valid)
            fault(s,RRPB_TX_INTERLOCK,now);
        else if (!in->request) {
            s->phase=RRPB_TX_RELEASE;
            s->phase_since_ms=now;
        } else if (elapsed(now,s->phase_since_ms)>=c->prepare_timeout_ms &&
                   !in->ready)
            fault(s,RRPB_TX_PREP_TIMEOUT,now);
        else if (in->ready &&
                 elapsed(now,s->phase_since_ms)>=c->prekey_delay_ms) {
            s->phase=RRPB_TX_KEYED;
            s->phase_since_ms=now;
            s->keyed_since_ms=now;
        }
        break;
    case RRPB_TX_KEYED:
        /* Deassert KEY on the very same evaluation as a lost permit,
         * invalid source or watchdog expiry; no sequenced delay here. */
        if (!in->request_valid || !allowed || !in->ready_valid ||
            !in->ready)
            fault(s,RRPB_TX_INTERLOCK,now);
        else if (elapsed(now,s->keyed_since_ms)>=c->max_tx_ms)
            fault(s,RRPB_TX_WATCHDOG,now);
        else if (!in->request) {
            s->phase=RRPB_TX_RELEASE;
            s->phase_since_ms=now;
        }
        break;
    case RRPB_TX_RELEASE:
        /* Keep preparation relays asserted until *verified* hardware OFF.
         * No new request can shorten the release window. */
        if (safe_off &&
            elapsed(now,s->phase_since_ms)>=c->release_delay_ms) {
            s->phase=RRPB_TX_IDLE;
            s->phase_since_ms=now;
        } else if (elapsed(now,s->phase_since_ms)>=c->release_timeout_ms)
            fault(s,RRPB_TX_RELEASE_TIMEOUT,now);
        break;
    case RRPB_TX_FAULT:
        if (in->reset_fault && safe_off && in->request_valid &&
            !in->request) {
            s->phase=RRPB_TX_IDLE;
            s->fault=RRPB_TX_NO_FAULT;
            s->phase_since_ms=now;
        }
        break;
    default: return false;
    }
    out->phase=s->phase;
    out->fault=s->fault;
    out->faulted=s->phase==RRPB_TX_FAULT;
    out->key=s->phase==RRPB_TX_KEYED && in->request_valid &&
             in->request && allowed && in->ready_valid && in->ready &&
             elapsed(now,s->keyed_since_ms)<c->max_tx_ms;
    /* In a fault, releasing relays before confirming RF OFF is unsafe.
     * When RF_OFF is unknown, request holding relays but never KEY. */
    out->prepare=s->phase==RRPB_TX_PREPARE ||
                 s->phase==RRPB_TX_KEYED ||
                 s->phase==RRPB_TX_RELEASE ||
                 (s->phase==RRPB_TX_FAULT && !safe_off);
    out->tx_ready=out->key;
    return true;
}
static const rrpb_tx_sequence_api_v1 api={
    .size=sizeof(api),.abi_version=RRPB_TX_SEQUENCE_ABI_VERSION,
    .provider_id="rrpb.tx-sequence",.type_id=RRPB_TX_SEQUENCE_TYPE,
    .defaults=defaults,.configure=configure,.property_set=property_set,
    .reset=reset,.step=step
};
RRPB_EXPORT const rrpb_tx_sequence_api_v1 *rrpb_tx_sequence_entry_v1(uint32_t version) {
    return version==RRPB_TX_SEQUENCE_ABI_VERSION ? &api : NULL;
}
static const rrpb_block_descriptor blocks[]={
    {RRPB_TX_SEQUENCE_TYPE,"TX Sequencer / Interlock","Controls",1}
};
static const rrpb_module_descriptor descriptor={
    .size=sizeof(descriptor),
    .abi_version=RRPB_MODULE_ABI_VERSION,
    .abi_fingerprint=RRPB_MODULE_ABI_FINGERPRINT,
    .module_id="rrpb.tx-sequence",
    .generation=RRPB_GENERATION,
    .source_revision=RRPB_SOURCE_REVISION,
    .blocks=blocks,.block_count=sizeof(blocks)/sizeof(blocks[0])
};
RRPB_EXPORT const rrpb_module_descriptor *rrpb_module_query(void) {
    return &descriptor;
}
