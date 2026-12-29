/* SPDX-License-Identifier: MIT */
#include <rrpb/loader.h>
#include <glib.h>
#include <math.h>
#include <stdio.h>
int main(int argc,char **argv) {
    g_assert_cmpint(argc,==,2);
    rrpb_registry *registry=rrpb_registry_new(NULL);
    g_assert_nonnull(registry);
    char *error=NULL;
    g_assert_true(rrpb_registry_load(registry,argv[1],&error));
    rrpb_lease *lease=rrpb_registry_acquire(registry,RRPB_SLEW_TYPE);
    g_assert_nonnull(lease);
    g_assert_true(rrpb_lease_capabilities(lease)&RRPB_CAP_SLEW);
    const rrpb_slew_api_v1 *api=rrpb_lease_slew(lease);
    g_assert_nonnull(api);
    g_assert_cmpstr(api->input_port,==,"IN");
    g_assert_cmpstr(api->output_port,==,"OUT");
    rrpb_slew_config_v1 c;
    api->defaults(&c);
    g_assert_cmpfloat(c.rise_ms,==,500.);
    g_assert_true(api->property_set(&c,"rise_ms",1000.));
    g_assert_true(api->property_set(&c,"fall_ms",2000.));
    g_assert_false(api->property_set(&c,"rise_ms",-1.));
    g_assert_false(api->property_set(&c,"nonexistent",100.));
    g_assert_cmpfloat(c.rise_ms,==,1000.);
    g_assert_true(api->configure(&c));
    rrpb_slew_state_v1 a,b;
    api->reset(&a);api->reset(&b);
    bool valid=false;
    double out=NAN;
    g_assert_true(api->step(&a,&c,true,10.,0,&out,&valid));
    g_assert_true(valid);
    g_assert_cmpfloat(out,==,0.);
    g_assert_true(api->step(&a,&c,true,10.,100,&out,&valid));
    g_assert_cmpfloat_with_epsilon(out,1.,1e-9);
    g_assert_true(api->step(&a,&c,true,10.,200,&out,&valid));
    g_assert_cmpfloat_with_epsilon(out,2.,1e-9);
    /* Per-instance state must never be shared between nodes. */
    g_assert_true(api->step(&b,&c,true,9.,200,&out,&valid));
    g_assert_cmpfloat(out,==,0.);
    g_assert_true(api->step(&a,&c,true,0.,300,&out,&valid));
    g_assert_cmpfloat_with_epsilon(out,1.5,1e-9);
    /* Long pauses do not jump straight to target. */
    g_assert_true(api->step(&a,&c,true,10.,999999,&out,&valid));
    g_assert_cmpfloat_with_epsilon(out,2.5,1e-9);
    g_assert_true(api->step(&a,&c,false,10.,1000000,&out,&valid));
    g_assert_false(valid);
    g_assert_cmpfloat(out,==,0.);
    g_assert_true(api->step(&a,&c,true,10.,1000100,&out,&valid));
    g_assert_true(valid);
    g_assert_cmpfloat(out,==,0.);
    c.fall_ms=0.;
    g_assert_true(api->step(&a,&c,true,5.,1000200,&out,&valid));
    g_assert_cmpfloat_with_epsilon(out,1.,1e-9);
    g_assert_true(api->step(&a,&c,true,0.,1000300,&out,&valid));
    g_assert_cmpfloat(out,==,0.);
    c.rise_ms=-1.;
    g_assert_false(api->configure(&c));
    g_assert_false(api->step(&a,&c,true,10.,1000400,&out,&valid));
    c.rise_ms=1000.;
    g_assert_true(api->step(&a,&c,true,3.,1000400,&out,&valid));
    g_assert_true(valid);
    g_assert_true(api->step(&a,&c,true,3.,1,&out,&valid));
    g_assert_false(valid);
    rrpb_lease_release(lease);
    rrpb_registry_free(registry);
    puts("PASS: slew CV rise/fall, per-instance state, invalidation, clock reset");
    return 0;
}
