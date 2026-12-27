/* SPDX-License-Identifier: MIT */
#include <rrpb/instance.h>
#include <glib.h>
#include <string.h>

struct rrpb_instance {
    rrpb_lease *lease;
    void *processor;
    char *type_id;
    char *instance_id;
    uint32_t rate;
    uint32_t channels;
    /* Hot-swap gate: PCM callers never acquire a mutex or wait. */
    volatile gint swapping;
    volatile gint in_flight;
    GMutex replacement_lock;
};
static void error_set(char **error, const char *message) {
    if (error) *error = g_strdup(message);
}
static const rr_block_plugin_class_v1_t *
class_for(const rr_block_plugin_api_v1_t *api, const char *type) {
    if (!api) return NULL;
    for (uint32_t i = 0; i < api->class_count; ++i)
        if (api->classes[i].type_id &&
            !strcmp(api->classes[i].type_id, type))
            return &api->classes[i];
    return NULL;
}
static bool compatible(const rr_block_plugin_class_v1_t *old,
                       const rr_block_plugin_class_v1_t *next) {
    if (!old || !next || old->port_count != next->port_count)
        return false;
    for (uint32_t i = 0; i < old->port_count; ++i) {
        const rr_block_plugin_port_v1_t *a = &old->ports[i];
        bool found = false;
        for (uint32_t j = 0; j < next->port_count; ++j) {
            const rr_block_plugin_port_v1_t *b = &next->ports[j];
            if (a->id && b->id && !strcmp(a->id, b->id) &&
                a->signal == b->signal && a->output == b->output &&
                a->channels == b->channels) {
                found = true;
                break;
            }
        }
        if (!found) return false;
    }
    return true;
}
/* An entering callback increments before checking the closed gate.
 * Once swapping is published, callbacks can only exit without touching the
 * processor; a control-thread drain of in_flight == 0 is therefore safe. */
static bool enter_instance(rrpb_instance *instance) {
    g_atomic_int_inc(&instance->in_flight);
    if (g_atomic_int_get(&instance->swapping)) {
        g_atomic_int_add(&instance->in_flight, -1);
        return false;
    }
    return true;
}
static void leave_instance(rrpb_instance *instance) {
    g_atomic_int_add(&instance->in_flight, -1);
}
static bool drain_instance(rrpb_instance *instance, unsigned timeout_ms) {
    const gint64 deadline = g_get_monotonic_time() +
                           (gint64)timeout_ms * 1000;
    do {
        if (!g_atomic_int_get(&instance->in_flight)) return true;
        g_usleep(1000); /* control thread only */
    } while (g_get_monotonic_time() < deadline);
    return !g_atomic_int_get(&instance->in_flight);
}
static bool accepts(const rr_block_plugin_class_v1_t *klass,
                    uint32_t rate, uint32_t channels) {
    return klass && rate >= klass->rate_min && rate <= klass->rate_max &&
           channels == 1; /* runtime v1 has mono PCM process contract */
}
rrpb_instance *rrpb_instance_create(rrpb_registry *registry,
                                   const char *type_id,
                                   const char *instance_id,
                                   uint32_t rate, uint32_t channels,
                                   char **error) {
    if (error) *error = NULL;
    if (!registry || !type_id || !*type_id ||
        !instance_id || !*instance_id) {
        error_set(error, "Invalid block identity");
        return NULL;
    }
    rrpb_lease *lease = rrpb_registry_acquire(registry, type_id);
    if (!lease) {
        error_set(error, "Missing external module for block type");
        return NULL;
    }
    const rr_block_plugin_api_v1_t *api = rrpb_lease_runtime(lease);
    if (!api || !accepts(class_for(api, type_id), rate, channels)) {
        error_set(error, "External module lacks compatible executable class");
        rrpb_lease_release(lease);
        return NULL;
    }
    rr_block_plugin_instance_v1_t cfg = {instance_id, rate, channels};
    void *processor = api->create(type_id, &cfg);
    if (!processor) {
        error_set(error, "External module refused block creation");
        rrpb_lease_release(lease);
        return NULL;
    }
    rrpb_instance *instance = g_new0(rrpb_instance, 1);
    instance->lease = lease;
    instance->processor = processor;
    instance->type_id = g_strdup(type_id);
    instance->instance_id = g_strdup(instance_id);
    instance->rate = rate;
    instance->channels = channels;
    g_mutex_init(&instance->replacement_lock);
    return instance;
}
bool rrpb_instance_process(rrpb_instance *instance, const float *input,
                           float *output, size_t frames, float control) {
    if (!instance || !input || !output || !frames ||
        frames > RR_BLOCK_PLUGIN_MAX_PROCESS_FRAMES)
        return false;
    if (!enter_instance(instance)) {
        memset(output, 0, frames * sizeof(*output));
        return false;
    }
    const rr_block_plugin_api_v1_t *api = rrpb_lease_runtime(instance->lease);
    const bool ok = api && api->process(instance->processor, input, output,
                                       frames, control);
    leave_instance(instance);
    return ok;
}
bool rrpb_instance_set_number(rrpb_instance *instance,
                              const char *property, double value) {
    if (!instance || !property) return false;
    /* Property writes must not race PCM processing or a replacement.
     * Suspend callbacks briefly on the control thread; PCM never locks. */
    g_mutex_lock(&instance->replacement_lock);
    g_atomic_int_set(&instance->swapping, 1);
    bool ok = false;
    if (drain_instance(instance, 2000)) {
        const rr_block_plugin_api_v1_t *api = rrpb_lease_runtime(instance->lease);
        ok = api && api->set_number &&
             api->set_number(instance->processor, property, value);
    }
    g_atomic_int_set(&instance->swapping, 0);
    g_mutex_unlock(&instance->replacement_lock);
    return ok;
}
bool rrpb_instance_get_number(const rrpb_instance *instance,
                              const char *property, double *value) {
    if (!instance || !property || !value) return false;
    rrpb_instance *mutable_instance = (rrpb_instance *)instance;
    if (!enter_instance(mutable_instance)) return false;
    const rr_block_plugin_api_v1_t *api = rrpb_lease_runtime(instance->lease);
    const bool ok = api && api->get_number &&
                    api->get_number(instance->processor, property, value);
    leave_instance(mutable_instance);
    return ok;
}
uint64_t rrpb_instance_generation(const rrpb_instance *instance) {
    return instance ? rrpb_lease_module(instance->lease)->generation : 0;
}
const char *rrpb_instance_type_id(const rrpb_instance *instance) {
    return instance ? instance->type_id : NULL;
}
bool rrpb_instance_replace_quiesced(rrpb_instance *instance,
                                     rrpb_registry *registry,
                                     char **error) {
    if (error) *error = NULL;
    if (!instance || !registry) {
        error_set(error, "Invalid block replacement");
        return false;
    }
    rrpb_lease *next = rrpb_registry_acquire(registry, instance->type_id);
    if (!next) {
        error_set(error, "Missing replacement module");
        return false;
    }
    const uint64_t old_generation = rrpb_instance_generation(instance);
    const uint64_t new_generation = rrpb_lease_module(next)->generation;
    if (!strcmp(rrpb_lease_module(instance->lease)->module_id,
                rrpb_lease_module(next)->module_id) &&
        new_generation == old_generation) {
        rrpb_lease_release(next);
        return true;
    }
    const rr_block_plugin_api_v1_t *old_api =
        rrpb_lease_runtime(instance->lease);
    const rr_block_plugin_api_v1_t *new_api = rrpb_lease_runtime(next);
    const rr_block_plugin_class_v1_t *old_class =
        class_for(old_api, instance->type_id);
    const rr_block_plugin_class_v1_t *new_class =
        class_for(new_api, instance->type_id);
    if (!old_api || !new_api ||
        !compatible(old_class, new_class) ||
        !accepts(new_class, instance->rate, instance->channels)) {
        error_set(error, "Replacement port or rate schema incompatible");
        rrpb_lease_release(next);
        return false;
    }
    uint8_t *bytes = g_malloc(RR_BLOCK_PLUGIN_MAX_STATE_BYTES);
    rr_block_plugin_state_v1_t state = {
        .capacity = RR_BLOCK_PLUGIN_MAX_STATE_BYTES, .bytes = bytes
    };
    if (!old_api->save_state(instance->processor, &state) ||
        !state.format_version || !state.length ||
        state.length > state.capacity) {
        error_set(error, "Cannot save old provider state");
        g_free(bytes);
        rrpb_lease_release(next);
        return false;
    }
    rr_block_plugin_instance_v1_t cfg = {
        instance->instance_id, instance->rate, instance->channels
    };
    void *replacement = new_api->create(instance->type_id, &cfg);
    if (!replacement || !new_api->load_state(replacement, &state)) {
        if (replacement) new_api->destroy(replacement);
        error_set(error, "Replacement refused state restore");
        g_free(bytes);
        rrpb_lease_release(next);
        return false;
    }
    g_free(bytes);
    /* Caller guarantees zero concurrent references before publication. */
    rrpb_lease *old_lease = instance->lease;
    void *old_processor = instance->processor;
    instance->lease = next;
    instance->processor = replacement;
    old_api->destroy(old_processor);
    rrpb_lease_release(old_lease);
    return true;
}
bool rrpb_instance_replace_live(rrpb_instance *instance,
                                 rrpb_registry *registry,
                                 unsigned timeout_ms, char **error) {
    if (error) *error = NULL;
    if (!instance || !registry || !timeout_ms) {
        error_set(error, "Invalid live replacement request");
        return false;
    }
    g_mutex_lock(&instance->replacement_lock);
    g_atomic_int_set(&instance->swapping, 1);
    bool ok = false;
    if (drain_instance(instance, timeout_ms))
        ok = rrpb_instance_replace_quiesced(instance, registry, error);
    else
        error_set(error, "Timed out draining module callbacks");
    g_atomic_int_set(&instance->swapping, 0);
    g_mutex_unlock(&instance->replacement_lock);
    return ok;
}
void rrpb_instance_destroy_quiesced(rrpb_instance *instance) {
    if (!instance) return;
    const rr_block_plugin_api_v1_t *api = rrpb_lease_runtime(instance->lease);
    api->destroy(instance->processor);
    rrpb_lease_release(instance->lease);
    g_mutex_clear(&instance->replacement_lock);
    g_free(instance->type_id);
    g_free(instance->instance_id);
    g_free(instance);
}
