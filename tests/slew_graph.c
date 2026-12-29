/* SPDX-License-Identifier: MIT */
#include <rrpb/slew.graph.h>
#include <glib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
typedef struct {
    double in;
    bool input_valid;
    double out;
    bool valid,ramping;
    int writes;
} ctx;
static bool read_cv(const char *source,double *value,void *user) {
    ctx *c=user;
    if(strcmp(source,"source.cv") || !c->input_valid)return false;
    *value=c->in;
    return true;
}
static void publish_cv(const char *node,bool valid,double value,
                       bool ramping,void *user) {
    ctx *c=user;
    g_assert_cmpstr(node,==,"slew.1");
    c->out=value;c->valid=valid;c->ramping=ramping;c->writes++;
}
int main(int argc,char **argv) {
    g_assert_cmpint(argc,==,2);
    rrpb_registry *registry=rrpb_registry_new(NULL);
    g_assert_nonnull(registry);
    char *error=NULL;
    g_assert_true(rrpb_registry_load(registry,argv[1],&error));
    rrpb_slew_graph *graph=rrpb_slew_graph_new(registry);
    g_assert_nonnull(graph);
    g_assert_true(rrpb_slew_graph_add(graph,"slew.1",NULL));
    g_assert_false(rrpb_slew_graph_add(graph,"slew.1",NULL));
    g_assert_cmpuint(rrpb_slew_graph_count(graph),==,1);
    rrpb_slew_view view;
    g_assert_true(rrpb_slew_graph_get(graph,"slew.1",&view));
    g_assert_cmpfloat(view.config.rise_ms,==,500.);
    g_assert_true(rrpb_slew_graph_property(graph,"slew.1","rise_ms",1000.));
    g_assert_true(rrpb_slew_graph_property(graph,"slew.1","fall_ms",2000.));
    g_assert_false(rrpb_slew_graph_property(graph,"slew.1","rise_ms",-3.));
    g_assert_false(rrpb_slew_graph_property(graph,"slew.1","fake",20.));
    ctx c={.in=10.,.input_valid=true};
    g_assert_true(rrpb_slew_graph_tick(graph,0,read_cv,publish_cv,&c));
    g_assert_false(c.valid);
    g_assert_true(rrpb_slew_graph_connect(graph,"slew.1","source.cv"));
    g_assert_true(rrpb_slew_graph_tick(graph,100,read_cv,publish_cv,&c));
    g_assert_true(c.valid);g_assert_true(c.ramping);
    g_assert_cmpfloat(c.out,==,0.);
    g_assert_true(rrpb_slew_graph_tick(graph,200,read_cv,publish_cv,&c));
    g_assert_cmpfloat_with_epsilon(c.out,1.,1e-9);
    c.in=0.;
    g_assert_true(rrpb_slew_graph_tick(graph,300,read_cv,publish_cv,&c));
    g_assert_cmpfloat_with_epsilon(c.out,.5,1e-9);
    c.input_valid=false;
    g_assert_true(rrpb_slew_graph_tick(graph,400,read_cv,publish_cv,&c));
    g_assert_false(c.valid);g_assert_false(c.ramping);
    c.input_valid=true;
    g_assert_true(rrpb_slew_graph_tick(graph,500,read_cv,publish_cv,&c));
    g_assert_true(c.valid);g_assert_cmpfloat(c.out,==,0.);
    g_assert_true(rrpb_slew_graph_connect(graph,"slew.1",""));
    g_assert_true(rrpb_slew_graph_tick(graph,600,read_cv,publish_cv,&c));
    g_assert_false(c.valid);
    g_assert_true(rrpb_slew_graph_get(graph,"slew.1",&view));
    g_assert_false(view.valid);
    g_assert_cmpstr(view.input_source,==,"");
    char *snapshot=rrpb_slew_graph_export(graph);
    g_assert_nonnull(snapshot);
    g_assert_true(rrpb_slew_graph_import(graph,snapshot));
    g_assert_true(rrpb_slew_graph_get(graph,"slew.1",&view));
    g_assert_false(view.valid);
    g_assert_cmpfloat(view.config.rise_ms,==,1000.);
    g_assert_false(rrpb_slew_graph_import(graph,"[slew]\\nversion=99\\n"));
    g_assert_cmpuint(rrpb_slew_graph_count(graph),==,1);
    g_free(snapshot);
    g_assert_true(rrpb_slew_graph_remove(graph,"slew.1"));
    g_assert_cmpuint(rrpb_slew_graph_count(graph),==,0);
    rrpb_slew_graph_free(graph);
    rrpb_registry_free(registry);
    puts("PASS: shared local/remote slew graph wiring, properties, ticks and invalidation");
    return 0;
}
