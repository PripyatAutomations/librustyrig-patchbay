/* SPDX-License-Identifier: MIT */
#include <rrpb/loader.h>
#include <glib.h>
#include <math.h>
#include <stdio.h>
int main(int argc, char **argv) {
    g_assert_cmpint(argc,==,2);
    rrpb_registry *r=rrpb_registry_new(NULL);
    g_assert_nonnull(r);
    char *error=NULL;
    g_assert_true(rrpb_registry_load(r,argv[1],&error));
    rrpb_lease *l=rrpb_registry_acquire(r,"meter:voltage");
    g_assert_nonnull(l);
    const rrpb_meter_api_v1 *a=rrpb_lease_meter(l);
    g_assert_nonnull(a);
    g_assert_cmpstr(a->provider_id,==,"rrpb.meters");
    rrpb_meter_sample_v1 s={.size=sizeof(s)};
    g_assert_true(a->cv(5.,true,&s));
    g_assert_true(s.valid);
    g_assert_cmpfloat(s.volts,==,5.);
    g_assert_true(a->cv(NAN,true,&s));
    g_assert_false(s.valid);
    float input[]={0.5f,-1.f,0.5f,0.f};
    g_assert_true(a->pcm(input,4,true,&s));
    g_assert_true(s.valid);
    g_assert_cmpfloat(s.volts,==,10.);
    g_assert_cmpuint(s.frames,==,4);
    g_assert_cmpfloat_with_epsilon(s.rms,10.*sqrt(0.375),1e-9);
    int16_t stereo[]={16384,-32768,0,32767,8192,0};
    g_assert_true(a->pcm_s16(stereo,3,2,1,true,&s));
    g_assert_true(s.valid);
    g_assert_cmpfloat(s.volts,==,10.);
    g_assert_cmpuint(s.frames,==,3);
    g_assert_false(a->pcm_s16(stereo,3,2,2,true,&s));
    g_assert_true(a->pcm(NULL,0,false,&s));
    g_assert_false(s.valid);
    float bad[]={NAN};
    g_assert_true(a->pcm(bad,1,true,&s));
    g_assert_false(s.valid);
    g_assert_false(a->pcm(NULL,1,true,&s));
    rrpb_lease_release(l);
    rrpb_registry_free(r);
    puts("PASS: lease-backed voltage and PCM peak/RMS meter provider");
    return 0;
}
