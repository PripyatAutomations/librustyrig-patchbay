/* SPDX-License-Identifier: MIT */
#include <rrpb/handoff.h>
#include <glib.h>
#include <string.h>

typedef struct {
    rrpb_lease *next;
    void *prepared;
    const rr_block_plugin_api_v1_t *old_api;
    const rr_block_plugin_api_v1_t *next_api;
} rrpb_prepared;

static const rr_block_plugin_class_v1_t *find_class(
    const rr_block_plugin_api_v1_t *api, const char *id)
{
    if (!api || !id) return NULL;
    for (uint32_t i = 0; i < api->class_count; i++)
        if (!strcmp(api->classes[i].type_id, id)) return &api->classes[i];
    return NULL;
}

static bool compatible(const rr_block_plugin_class_v1_t *a,
                       const rr_block_plugin_class_v1_t *b,
                       const rr_block_plugin_instance_v1_t *config)
{
    if (!a || !b || !config || !config->instance_id ||
        !config->rate || !config->channels ||
        config->rate < a->rate_min || config->rate > a->rate_max ||
        config->rate < b->rate_min || config->rate > b->rate_max ||
        a->port_count != b->port_count)
        return false;

    /* Stable symbolic socket IDs, not display labels or array position. */
    for (uint32_t i = 0; i < a->port_count; i++) {
        bool found = false;
        for (uint32_t j = 0; j < b->port_count; j++) {
            const rr_block_plugin_port_v1_t *p = &a->ports[i];
            const rr_block_plugin_port_v1_t *q = &b->ports[j];
            if (!strcmp(p->id, q->id)) {
                if (p->signal != q->signal || p->output != q->output ||
                    p->channels != q->channels)
                    return false;
                found = true;
                break;
            }
        }
        if (!found) return false;
    }
    return true;
}

static void cleanup(rrpb_prepared *items, size_t n)
{
    if (!items) return;
    for (size_t i = 0; i < n; i++) {
        if (items[i].prepared)
            items[i].next_api->destroy(items[i].prepared);
        rrpb_lease_release(items[i].next);
    }
    g_free(items);
}

int rrpb_registry_handoff(rrpb_registry *registry, rrpb_live_block *blocks,
                          size_t count, const rrpb_graph_barrier *barrier,
                          char **error)
{
    rrpb_prepared *items = NULL;
    bool suspended = false;
    size_t changing = 0;
    const char *failure = "Module handoff rejected";
    uint8_t *buffer = NULL;

    if (error) *error = NULL;
    if (!registry || (!blocks && count) || count > 4096 || !barrier ||
        !barrier->suspend || !barrier->resume) {
        if (error) *error = g_strdup("Invalid graph handoff arguments");
        return -1;
    }
    if (!count) return 0;
    items = g_new0(rrpb_prepared, count);
    for (size_t i = 0; i < count; i++) {
        rrpb_live_block *live = &blocks[i];
        /* Fixed-size host slot tables may contain inactive entries. */
        if (!live->lease && !live->instance && !live->type_id)
            continue;
        if (!live->lease || !live->instance || !live->type_id ||
            !live->config.instance_id) {
            failure = "Graph has an invalid live module instance";
            goto failed;
        }
        const rrpb_module_descriptor *old = rrpb_lease_module(live->lease);
        const rr_block_plugin_api_v1_t *old_api = rrpb_lease_runtime(live->lease);
        rrpb_lease *candidate = rrpb_registry_acquire(registry, live->type_id);
        if (!candidate) {
            failure = "Block type disappeared from module registry";
            goto failed;
        }
        const rrpb_module_descriptor *next = rrpb_lease_module(candidate);
        if (next->generation <= old->generation &&
            !strcmp(next->module_id, old->module_id)) {
            rrpb_lease_release(candidate);
            continue;
        }
        const rr_block_plugin_api_v1_t *next_api = rrpb_lease_runtime(candidate);
        if (!old_api || !next_api ||
            strcmp(next->module_id, old->module_id) ||
            !compatible(find_class(old_api, live->type_id),
                        find_class(next_api, live->type_id), &live->config)) {
            rrpb_lease_release(candidate);
            failure = "Executable ABI, module ownership or port schema changed";
            goto failed;
        }
        items[i].old_api = old_api;
        items[i].next_api = next_api;
        items[i].next = candidate;
        changing++;
    }
    if (!changing) {
        cleanup(items, count);
        return 0;
    }

    /* The host parks TX safely and drains ALL references to module callbacks.
     * No module processing or property read/write is permitted until resume.
     */
    if (!barrier->suspend(barrier->user)) {
        failure = "Graph declined quiescence (TX/PTT or callback still active)";
        goto failed;
    }
    suspended = true;
    buffer = g_malloc(RR_BLOCK_PLUGIN_MAX_STATE_BYTES);
    for (size_t i = 0; i < count; i++) {
        if (!items[i].next) continue;
        rrpb_live_block *live = &blocks[i];
        rr_block_plugin_state_v1_t state = {
            .capacity = RR_BLOCK_PLUGIN_MAX_STATE_BYTES, .bytes = buffer
        };
        if (!items[i].old_api->save_state(live->instance, &state) ||
            !state.format_version || !state.length ||
            state.length > state.capacity) {
            failure = "Unable to serialize live processor state";
            goto failed;
        }
        items[i].prepared = items[i].next_api->create(live->type_id,
                                                        &live->config);
        if (!items[i].prepared ||
            !items[i].next_api->load_state(items[i].prepared, &state)) {
            failure = "Replacement processor rejected saved state";
            goto failed;
        }
    }

    /* Atomic with respect to graph callbacks: the suspension barrier holds.
     * All potentially failing work has completed before the first swap.
     */
    for (size_t i = 0; i < count; i++) {
        if (!items[i].next) continue;
        rrpb_live_block *live = &blocks[i];
        items[i].old_api->destroy(live->instance);
        rrpb_lease_release(live->lease);
        live->instance = items[i].prepared;
        live->lease = items[i].next;
        items[i].prepared = NULL;
        items[i].next = NULL;
    }
    g_free(buffer);
    cleanup(items, count);
    barrier->resume(barrier->user);
    return (int)changing;

failed:
    g_free(buffer);
    cleanup(items, count);
    if (suspended) barrier->resume(barrier->user);
    if (error) *error = g_strdup(failure);
    return -1;
}
