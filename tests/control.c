/* SPDX-License-Identifier: MIT */
#include <rrpb/loader.h>
#include <math.h>
#include <glib.h>
#include <stdio.h>
#include <string.h>

static double run(const rrpb_control_api_v1 *api, const char *type,
                  const double *inputs, uint32_t count) {
    double out = -1;
    g_assert_true(api->evaluate(type, inputs, count, &out));
    g_assert_true(isfinite(out));
    return out;
}
int main(int argc, char **argv) {
    g_assert_cmpint(argc, ==, 3);
    rrpb_registry *registry = rrpb_registry_new(NULL);
    char *error = NULL;
    g_assert_true(rrpb_registry_load(registry, argv[1], &error));
    g_assert_true(rrpb_registry_load(registry, argv[2], &error));
    rrpb_catalog_entry snapshot[10];
    memset(snapshot,0,sizeof(snapshot));
    g_assert_cmpuint(rrpb_registry_catalog(registry,NULL,0),==,10);
    g_assert_cmpuint(rrpb_registry_catalog(registry,snapshot,10),==,10);
    unsigned capabilities=0;
    for(unsigned i=0;i<10;i++) {
        g_assert_true(snapshot[i].type_id[0]!=0);
        g_assert_true(snapshot[i].module_id[0]!=0);
        g_assert_true(snapshot[i].generation!=0);
        g_assert_true(snapshot[i].control_runtime);
        g_assert_false(snapshot[i].pcm_runtime);
        capabilities++;
    }
    g_assert_cmpuint(capabilities,==,10);
    rrpb_lease *logic = rrpb_registry_acquire(registry, "gate:AND");
    rrpb_lease *routing = rrpb_registry_acquire(registry, "switch:ab");
    g_assert_nonnull(logic); g_assert_nonnull(routing);
    const rrpb_control_api_v1 *a = rrpb_lease_control(logic);
    const rrpb_control_api_v1 *b = rrpb_lease_control(routing);
    g_assert_nonnull(a); g_assert_nonnull(b);
    /* Typed execution lives on the same leased AND block, not a
     * separately registered signal-gate family. */
    g_assert_true(rrpb_lease_capabilities(logic) & RRPB_CAP_LOGIC_SIGNAL);
    g_assert_null(rrpb_lease_logic_signal(routing));
    const rrpb_logic_signal_api_v1 *signal=rrpb_lease_logic_signal(logic);
    g_assert_nonnull(signal);
    float samples[]={0.25f,-0.25f}, muted[]={1.f,1.f};
    const rrpb_logic_signal_input pcm={
        RRPB_LOGIC_PCM_F32,1,2,samples,sizeof(samples),true};
    rrpb_logic_signal_output output={muted,sizeof(muted),0,false};
    g_assert_true(signal->process("gate:AND",(double[]){0},1,&pcm,&output));
    g_assert_true(output.valid);
    g_assert_cmpfloat(muted[0],==,0.f);
    g_assert_cmpfloat(muted[1],==,0.f);
    g_assert_true(signal->process("gate:AND",(double[]){10},1,&pcm,&output));
    g_assert_cmpfloat(muted[0],==,samples[0]);
    g_assert_cmpfloat(muted[1],==,samples[1]);

    g_assert_cmpuint(a->class_count, ==, 9);
    g_assert_cmpuint(b->class_count, ==, 1);
    const double high[] = {10, 10}, mix[] = {10, 0}, mid[] = {5};
    g_assert_cmpfloat(run(a,"gate:AND",high,2), ==, 10);
    g_assert_cmpfloat(run(a,"gate:AND",mix,2), ==, 0);
    g_assert_cmpfloat(run(a,"gate:OR",mix,2), ==, 10);
    g_assert_cmpfloat(run(a,"gate:XOR",mix,2), ==, 10);
    g_assert_cmpfloat(run(a,"gate:NAND",high,2), ==, 0);
    g_assert_cmpfloat(run(a,"gate:NOR",mix,2), ==, 0);
    g_assert_cmpfloat(run(a,"gate:XNOR",high,2), ==, 10);
    g_assert_cmpfloat(run(a,"gate:NOT",mid,1), ==, 5);
    g_assert_cmpfloat(run(a,"gate:NOT",(double[]){0},1), ==, 10);
    g_assert_cmpfloat(run(a,"gate:NOT",(double[]){10},1), ==, 0);
    /* Saved host graphs can have up to 32 control inputs per gate.
     * These must evaluate exactly like the standard two-input classes. */
    const double three[] = {10., 10., 0.};
    const double four[] = {10., 10., 0., 10.};
    const double low_three[] = {0., 0., 0.};
    double many[32] = {0.};
    for(unsigned i=0;i<32;i++)many[i]=10.;
    g_assert_cmpfloat(run(a,"gate:AND",three,3), ==, 0.);
    g_assert_cmpfloat(run(a,"gate:OR",three,3), ==, 10.);
    g_assert_cmpfloat(run(a,"gate:NAND",three,3), ==, 10.);
    g_assert_cmpfloat(run(a,"gate:NOR",low_three,3), ==, 10.);
    g_assert_cmpfloat(run(a,"gate:XOR",four,4), ==, 10.);
    g_assert_cmpfloat(run(a,"gate:XNOR",four,4), ==, 0.);
    g_assert_cmpfloat(run(a,"gate:AND",many,32), ==, 10.);
    many[31]=0.;
    g_assert_cmpfloat(run(a,"gate:AND",many,32), ==, 0.);
    g_assert_cmpfloat(run(a,"gate:XOR",many,32), ==, 10.);

    g_assert_cmpfloat(run(a,"true",NULL,0), ==, 10);
    g_assert_cmpfloat(run(a,"false",NULL,0), ==, 0);
    const double sw0[] = {2,9,0}, sw1[] = {2,9,10};
    g_assert_cmpfloat(run(b,"switch:ab",sw0,3), ==, 2);
    g_assert_cmpfloat(run(b,"switch:ab",sw1,3), ==, 9);
    double out = 123;
    g_assert_false(a->evaluate("gate:AND",mix,1,&out));
    g_assert_false(a->evaluate("gate:AND",NULL,2,&out));
    g_assert_false(a->evaluate("gate:OR",many,33,&out));
    g_assert_false(a->evaluate("gate:NOT",mix,2,&out));
    g_assert_false(a->evaluate("true",mix,2,&out));
    g_assert_false(a->evaluate("gate:AND",(double[]){10.,INFINITY},2,&out));
    g_assert_false(b->evaluate("switch:ab",(double[]){2,9,NAN},3,&out));
    g_assert_false(b->evaluate("switch:ab",(double[]){2,9,10},3,NULL));
    g_assert_false(a->evaluate("gate:UNKNOWN",mix,2,&out));
    g_assert_null(rrpb_lease_runtime(logic));
    rrpb_lease_release(logic);rrpb_lease_release(routing);
    rrpb_registry_free(registry);
    puts("PASS: portable CV gates and A/B selector through generation-pinned ABI");
    return 0;
}
