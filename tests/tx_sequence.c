/* SPDX-License-Identifier: MIT */
#include <rrpb/loader.h>
#include <glib.h>
#include <stdio.h>
static rrpb_tx_sequence_input_v1 inputs(bool req,bool ready,bool off) {
    return (rrpb_tx_sequence_input_v1){
        .request_valid=true,.request=req,
        .permit_valid=true,.permit=true,
        .ready_valid=true,.ready=ready,
        .rf_off_valid=true,.rf_off=off
    };
}
int main(int argc,char **argv) {
    g_assert_cmpint(argc,==,2);
    rrpb_registry *reg=rrpb_registry_new(NULL);
    g_assert_nonnull(reg);
    char *error=NULL;
    g_assert_true(rrpb_registry_load(reg,argv[1],&error));
    rrpb_lease *lease=rrpb_registry_acquire(reg,RRPB_TX_SEQUENCE_TYPE);
    g_assert_nonnull(lease);
    g_assert_true(rrpb_lease_capabilities(lease)&RRPB_CAP_TX_SEQUENCE);
    const rrpb_tx_sequence_api_v1 *api=rrpb_lease_tx_sequence(lease);
    g_assert_nonnull(api);
    rrpb_tx_sequence_config_v1 c;api->defaults(&c);
    g_assert_true(api->configure(&c));
    g_assert_false(api->property_set(&c,"max_tx_ms",0));
    g_assert_false(api->property_set(&c,"prekey_delay_ms",9000));
    g_assert_cmpuint(c.prekey_delay_ms,==,50);
    rrpb_tx_sequence_state_v1 s;api->reset(&s);
    rrpb_tx_sequence_output_v1 o;
    rrpb_tx_sequence_input_v1 in=inputs(false,false,true);
#define T(ms) g_assert_true(api->step(&s,&c,&in,(ms),&o))
    T(0);
    g_assert_cmpuint(o.phase,==,RRPB_TX_IDLE);
    g_assert_false(o.prepare);g_assert_false(o.key);
    in.request=true;T(1);
    g_assert_cmpuint(o.phase,==,RRPB_TX_PREPARE);
    g_assert_true(o.prepare);g_assert_false(o.key);
    in.ready=true;T(49);g_assert_false(o.key);
    T(51);g_assert_true(o.key);
    g_assert_cmpuint(o.phase,==,RRPB_TX_KEYED);
    /* Releasing PTT dekeys synchronously; prep stays up until RF OFF
     * and the minimum release hold time both complete. */
    in.request=false;in.rf_off=false;T(52);
    g_assert_false(o.key);g_assert_true(o.prepare);
    /* Repeated PTT during release must not shortcut the interlock. */
    in.request=true;T(70);g_assert_false(o.key);
    in.rf_off=true;T(151);g_assert_true(o.prepare);
    T(152);g_assert_false(o.prepare);
    g_assert_cmpuint(o.phase,==,RRPB_TX_IDLE);
    in.request=false;T(153);
    in.request=true;T(154);g_assert_false(o.key);
    T(204);g_assert_true(o.key);
    /* Watchdog forces KEY low despite a continuously asserted request. */
    T(180204);g_assert_false(o.key);
    g_assert_true(o.faulted);
    g_assert_cmpuint(o.fault,==,RRPB_TX_WATCHDOG);
    T(180205);g_assert_false(o.key);
    in.request=false;in.reset_fault=true;T(180206);
    g_assert_false(o.faulted);g_assert_false(o.key);
    /* Loss of a permit is an immediate dekey and a latched fault. */
    in.reset_fault=false;in.request=true;T(180207);
    T(180257);g_assert_true(o.key);
    in.permit_valid=false;in.rf_off=false;T(180258);
    g_assert_false(o.key);g_assert_true(o.prepare);
    g_assert_true(o.faulted);
    in.reset_fault=true;in.request=false;T(180259);
    g_assert_true(o.faulted); /* cannot reset without RF OFF */
    in.rf_off=true;T(180260);
    g_assert_false(o.faulted);g_assert_false(o.prepare);
    /* A high PTT during restore must never key after a silent reconnect. */
    api->reset(&s);
    in=inputs(true,true,true);T(0);
    g_assert_false(o.key);g_assert_true(o.faulted);
    /* Unresponsive relay READY times out before PTT assert. */
    api->reset(&s);
    in=inputs(false,false,true);T(0);
    in.request=true;T(1);
    T(2001);g_assert_true(o.faulted);
    g_assert_cmpuint(o.fault,==,RRPB_TX_PREP_TIMEOUT);
    /* Release confirmation timeout keeps prep asserted until OFF proven. */
    api->reset(&s);in=inputs(false,true,true);T(0);
    in.request=true;T(1);T(51);g_assert_true(o.key);
    in.request=false;in.rf_off=false;T(52);
    T(2052);g_assert_true(o.faulted);
    g_assert_cmpuint(o.fault,==,RRPB_TX_RELEASE_TIMEOUT);
    g_assert_true(o.prepare);g_assert_false(o.key);
    rrpb_lease_release(lease);
    rrpb_registry_free(reg);
    puts("PASS: TX sequencer prekey, dekey, relay hold, watchdog, interlock, restore");
    return 0;
}
