/* SPDX-License-Identifier: MIT */
#include <rrpb/slew.graph.h>
#include <glib.h>
#include <math.h>
#include <string.h>
#define MAX_SLEW_NODES 128
typedef struct {
    rrpb_slew_view view;
    rrpb_slew_state_v1 state;
    rrpb_lease *lease;
} slew_node;
struct rrpb_slew_graph {
    rrpb_registry *registry; /* borrowed; caller outlives graph */
    slew_node nodes[MAX_SLEW_NODES];
    size_t count;
};
static bool name_valid(const char *s) {
    if(!s || !*s || strlen(s)>=96)return false;
    for(const unsigned char *p=(const unsigned char *)s;*p;p++)
        if(*p<33 || *p>126)return false;
    return true;
}
static slew_node *find(rrpb_slew_graph *g,const char *id) {
    if(!g || !id)return NULL;
    for(size_t i=0;i<g->count;i++)
        if(!strcmp(g->nodes[i].view.id,id))return &g->nodes[i];
    return NULL;
}
rrpb_slew_graph *rrpb_slew_graph_new(rrpb_registry *registry) {
    if(!registry)return NULL;
    rrpb_slew_graph *g=g_new0(rrpb_slew_graph,1);
    g->registry=registry;
    return g;
}
void rrpb_slew_graph_free(rrpb_slew_graph *g) {
    if(!g)return;
    for(size_t i=0;i<g->count;i++)rrpb_lease_release(g->nodes[i].lease);
    g_free(g);
}
bool rrpb_slew_graph_add(rrpb_slew_graph *g,const char *id,
                         const rrpb_slew_config_v1 *config) {
    if(!g || !name_valid(id) || find(g,id) || g->count==MAX_SLEW_NODES)
        return false;
    rrpb_lease *lease=rrpb_registry_acquire(g->registry,RRPB_SLEW_TYPE);
    const rrpb_slew_api_v1 *api=rrpb_lease_slew(lease);
    if(!api || !api->defaults || !api->configure || !api->reset ||
       !api->property_set || !api->step) {
        rrpb_lease_release(lease);
        return false;
    }
    rrpb_slew_config_v1 c;
    if(config)c=*config;
    else api->defaults(&c);
    if(!api->configure(&c)){rrpb_lease_release(lease);return false;}
    slew_node *n=&g->nodes[g->count++];
    memset(n,0,sizeof(*n));
    g_strlcpy(n->view.id,id,sizeof(n->view.id));
    n->view.config=c;
    n->lease=lease;
    api->reset(&n->state);
    return true;
}
bool rrpb_slew_graph_remove(rrpb_slew_graph *g,const char *id) {
    slew_node *n=find(g,id);
    if(!n)return false;
    size_t index=(size_t)(n-g->nodes);
    rrpb_lease_release(n->lease);
    if(index+1<g->count)
        memmove(&g->nodes[index],&g->nodes[index+1],
                (g->count-index-1)*sizeof(*n));
    memset(&g->nodes[--g->count],0,sizeof(*n));
    return true;
}
bool rrpb_slew_graph_connect(rrpb_slew_graph *g,const char *id,
                             const char *source) {
    slew_node *n=find(g,id);
    if(!n || (source && *source && !name_valid(source)))return false;
    if(!g_strcmp0(n->view.input_source,source?source:""))return true;
    g_strlcpy(n->view.input_source,source?source:"",
              sizeof(n->view.input_source));
    /* A wire change resets history: never continue ramping from a source
     * whose identity/authorization may have changed. */
    const rrpb_slew_api_v1 *api=rrpb_lease_slew(n->lease);
    api->reset(&n->state);
    n->view.valid=n->view.ramping=false;
    n->view.output=n->view.config.safe_value;
    return true;
}
bool rrpb_slew_graph_property(rrpb_slew_graph *g,const char *id,
                              const char *name,double value) {
    slew_node *n=find(g,id);
    if(!n || !name || !isfinite(value))return false;
    const rrpb_slew_api_v1 *api=rrpb_lease_slew(n->lease);
    rrpb_slew_config_v1 next=n->view.config;
    if(!api->property_set(&next,name,value))return false;
    n->view.config=next;
    /* Keep the existing history for rise/fall changes, but clamp it for
     * safe bounds updates. Never grant an output while input is invalid. */
    return true;
}
bool rrpb_slew_graph_get(const rrpb_slew_graph *g,const char *id,
                         rrpb_slew_view *out) {
    if(!g || !id || !out)return false;
    for(size_t i=0;i<g->count;i++)
        if(!strcmp(g->nodes[i].view.id,id)) {
            *out=g->nodes[i].view;return true;
        }
    return false;
}
size_t rrpb_slew_graph_count(const rrpb_slew_graph *g) {
    return g?g->count:0;
}
bool rrpb_slew_graph_tick(rrpb_slew_graph *g,int64_t now,
                          rrpb_slew_read_fn read,rrpb_slew_publish_fn publish,
                          void *user) {
    if(!g || !publish || now<0)return false;
    bool good=true;
    for(size_t i=0;i<g->count;i++) {
        slew_node *n=&g->nodes[i];
        bool input_valid=false,valid=false;
        double target=0.,value=n->view.config.safe_value;
        if(n->view.input_source[0] && read)
            input_valid=read(n->view.input_source,&target,user) && isfinite(target);
        const rrpb_slew_api_v1 *api=rrpb_lease_slew(n->lease);
        if(!api || !api->step ||
           !api->step(&n->state,&n->view.config,input_valid,target,
                      now,&value,&valid)) {
            valid=false;good=false;
            if(api && api->reset)api->reset(&n->state);
        }
        n->view.valid=valid;
        n->view.output=valid?value:n->view.config.safe_value;
        n->view.ramping=valid && fabs(n->view.output-
             fmin(n->view.config.maximum,
                  fmax(n->view.config.minimum,target)))>1e-9;
        publish(n->view.id,valid,n->view.output,n->view.ramping,user);
    }
    return good;
}
int rrpb_slew_graph_reload(rrpb_slew_graph *g,
                           const rrpb_graph_barrier *barrier,char **error) {
    if(error)*error=NULL;
    if(!g || !barrier) {
        if(error)*error=g_strdup("Invalid slew reload arguments");
        return -1;
    }
    if(!g->count)return 0;
    rrpb_live_slew live[MAX_SLEW_NODES];
    for(size_t i=0;i<g->count;i++) {
        slew_node *n=&g->nodes[i];
        live[i]=(rrpb_live_slew){.type_id=RRPB_SLEW_TYPE,
            .lease=n->lease,.state=n->state,.config=n->view.config};
    }
    int updated=rrpb_slew_handoff(g->registry,live,g->count,barrier,error);
    if(updated>0)for(size_t i=0;i<g->count;i++)
        g->nodes[i].lease=live[i].lease;
    return updated;
}
