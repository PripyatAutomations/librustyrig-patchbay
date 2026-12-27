// SPDX-License-Identifier: MIT
#include <rrpb/handoff.h>
#include <glib.h>
#include <string.h>
typedef struct {
    rrpb_lease *next;
    void *prepared;
    const rrpb_pcm_multiport_api_v1_t *old_api,*next_api;
} prepared;

static const rrpb_pcm_multiport_class_v1_t *find_class(
    const rrpb_pcm_multiport_api_v1_t *api,const char *id) {
    if(!api || !id)return NULL;
    for(uint32_t i=0;i<api->class_count;i++)
        if(api->classes[i].type_id && !strcmp(api->classes[i].type_id,id))
            return &api->classes[i];
    return NULL;
}
static bool compatible(const rrpb_pcm_multiport_class_v1_t *a,
                       const rrpb_pcm_multiport_class_v1_t *b,
                       const rr_block_plugin_instance_v1_t *cfg) {
    if(!a || !b || !cfg || !cfg->instance_id ||
       !cfg->rate || !cfg->channels ||
       cfg->rate<a->rate_min || cfg->rate>a->rate_max ||
       cfg->rate<b->rate_min || cfg->rate>b->rate_max ||
       a->pcm_inputs!=b->pcm_inputs || a->pcm_outputs!=b->pcm_outputs ||
       a->port_count!=b->port_count)return false;
    for(uint32_t i=0;i<a->port_count;i++) {
        bool found=false;
        for(uint32_t j=0;j<b->port_count;j++) {
            const rr_block_plugin_port_v1_t *p=&a->ports[i],*q=&b->ports[j];
            if(!strcmp(p->id,q->id)) {
                if(p->signal!=q->signal || p->output!=q->output ||
                   p->channels!=q->channels)return false;
                found=true;
                break;
            }
        }
        if(!found)return false;
    }
    return true;
}
static void cleanup(prepared *p,size_t count) {
    if(!p)return;
    for(size_t i=0;i<count;i++) {
        if(p[i].prepared)p[i].next_api->destroy(p[i].prepared);
        rrpb_lease_release(p[i].next);
    }
    g_free(p);
}
int rrpb_multiport_handoff(rrpb_registry *registry,
                           rrpb_live_multiport *blocks,size_t count,
                           const rrpb_graph_barrier *barrier,char **error) {
    if(error)*error=NULL;
    if(!registry || (!blocks && count) || count>4096 || !barrier ||
       !barrier->suspend || !barrier->resume) {
        if(error)*error=g_strdup("Invalid multiport graph handoff arguments");
        return -1;
    }
    if(!count)return 0;
    prepared *p=g_new0(prepared,count);
    const char *failure="Multiport handoff rejected";
    uint8_t *state_buffer=NULL;
    bool suspended=false;
    size_t changing=0;
    for(size_t i=0;i<count;i++) {
        rrpb_live_multiport *live=&blocks[i];
        if(!live->lease && !live->instance && !live->type_id)continue;
        if(!live->lease || !live->instance || !live->type_id ||
           !live->config.instance_id) {
            failure="Invalid live multiport instance";goto failed;
        }
        const rrpb_module_descriptor *old=rrpb_lease_module(live->lease);
        const rrpb_pcm_multiport_api_v1_t *old_api=
            rrpb_lease_multiport(live->lease);
        rrpb_lease *next=rrpb_registry_acquire(registry,live->type_id);
        if(!next) {
            failure="Multiport block type disappeared from registry";
            goto failed;
        }
        const rrpb_module_descriptor *candidate=rrpb_lease_module(next);
        if(candidate->generation<=old->generation &&
           !strcmp(candidate->module_id,old->module_id)) {
            rrpb_lease_release(next);
            continue;
        }
        const rrpb_pcm_multiport_api_v1_t *next_api=
            rrpb_lease_multiport(next);
        if(!old_api || !next_api ||
           strcmp(candidate->module_id,old->module_id) ||
           !compatible(find_class(old_api,live->type_id),
                       find_class(next_api,live->type_id),&live->config)) {
            rrpb_lease_release(next);
            failure="Multiport ABI, ownership or socket schema changed";
            goto failed;
        }
        p[i].old_api=old_api;
        p[i].next_api=next_api;
        p[i].next=next;
        changing++;
    }
    if(!changing) {
        cleanup(p,count);
        return 0;
    }
    if(!barrier->suspend(barrier->user)) {
        failure="Graph declined multiport suspension (PTT or callback active)";
        goto failed;
    }
    suspended=true;
    state_buffer=g_try_malloc(RR_BLOCK_PLUGIN_MAX_STATE_BYTES);
    if(!state_buffer) {
        failure="Could not allocate multiport migration buffer";
        goto failed;
    }
    for(size_t i=0;i<count;i++) {
        if(!p[i].next)continue;
        rrpb_live_multiport *live=&blocks[i];
        rr_block_plugin_state_v1_t state={
            .bytes=state_buffer,.capacity=RR_BLOCK_PLUGIN_MAX_STATE_BYTES
        };
        if(!p[i].old_api->save_state(live->instance,&state) ||
           !state.format_version || !state.length ||
           state.length>state.capacity) {
            failure="Could not serialize multiport state";
            goto failed;
        }
        p[i].prepared=p[i].next_api->create(live->type_id,&live->config);
        if(!p[i].prepared ||
           !p[i].next_api->load_state(p[i].prepared,&state)) {
            failure="New multiport module rejected saved state";
            goto failed;
        }
    }
    /* All-or-nothing publication under the host's PCM/PTT barrier. */
    for(size_t i=0;i<count;i++) {
        if(!p[i].next)continue;
        rrpb_live_multiport *live=&blocks[i];
        p[i].old_api->destroy(live->instance);
        rrpb_lease_release(live->lease);
        live->instance=p[i].prepared;
        live->lease=p[i].next;
        p[i].prepared=NULL;
        p[i].next=NULL;
    }
    g_free(state_buffer);
    cleanup(p,count);
    barrier->resume(barrier->user);
    return (int)changing;
failed:
    g_free(state_buffer);
    cleanup(p,count);
    if(suspended)barrier->resume(barrier->user);
    if(error)*error=g_strdup(failure);
    return -1;
}
