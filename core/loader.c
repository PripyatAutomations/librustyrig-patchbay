/* SPDX-License-Identifier: MIT */
#include <rrpb/loader.h>
#include <rrpb/engine.h>
#include <glib.h>
#include <gmodule.h>
#include <string.h>
#include <stddef.h>
typedef struct {
    GModule *lib;
    const rrpb_module_descriptor *spec;
    const rr_block_plugin_api_v1_t *runtime;
    const rrpb_control_api_v1 *control;
    const rrpb_logic_signal_api_v1 *logic_signal;
    const rrpb_pcm_multiport_api_v1_t *multiport;
    const rrpb_radio_dsp_api *radio;
    const rrpb_timer_api_v1 *timer;
    const rrpb_slew_api_v1 *slew;
    const rrpb_tx_sequence_api_v1 *tx_sequence;
    const rrpb_meter_api_v1 *meter;
    const rrpb_generator_api_v1 *generator;
    const rrpb_engine_api_v1 *engine;
    const rrpb_switch_api_v1 *switch_api;
    char *path;
    unsigned leases;
} generation;
struct rrpb_registry {
    GMutex lock;
    GPtrArray *generations;
    rrpb_host_api host;
};
struct rrpb_lease {
    rrpb_registry *registry;
    generation *gen;
    const rrpb_block_descriptor *block;
};
static void set_error(char **out, const char *msg) {
    if (out) *out = g_strdup(msg);
}
static void dispose_generation(generation *gen) {
    if (gen->runtime && gen->runtime->shutdown)
        gen->runtime->shutdown();
    if (gen->multiport && gen->multiport->shutdown)
        gen->multiport->shutdown();
    if (gen->spec->shutdown) gen->spec->shutdown();
    g_module_close(gen->lib);
    g_free(gen->path);
    g_free(gen);
}
rrpb_registry *rrpb_registry_new(const rrpb_host_api *host) {
    rrpb_registry *r;
    if (host && host->size < sizeof(rrpb_host_api)) return NULL;
    r = g_new0(rrpb_registry, 1);
    g_mutex_init(&r->lock);
    r->generations = g_ptr_array_new();
    r->host.size = sizeof r->host;
    if (host) r->host.log = host->log;
    return r;
}
bool rrpb_registry_load(rrpb_registry *r, const char *path, char **error) {
    GModule *lib;
    rrpb_module_query_fn query = NULL;
    rr_block_plugin_entry_v1_fn entry = NULL;
    rrpb_control_entry_v1_fn control_entry = NULL;
    rrpb_logic_signal_entry_v1_fn signal_entry = NULL;
    rrpb_pcm_multiport_entry_v1_fn multiport_entry = NULL;
    rrpb_radio_dsp_entry_fn radio_entry = NULL;
    const rrpb_radio_dsp_api *radio = NULL;
    rrpb_timer_entry_v1_fn timer_entry = NULL;
    rrpb_slew_entry_v1_fn slew_entry = NULL;
    rrpb_tx_sequence_entry_v1_fn tx_sequence_entry = NULL;
    rrpb_meter_entry_v1_fn meter_entry = NULL;
    rrpb_generator_entry_v1_fn generator_entry = NULL;
    rrpb_engine_entry_v1_fn engine_entry = NULL;
    rrpb_switch_entry_v1_fn switch_entry = NULL;
    const rrpb_switch_api_v1 *switch_api = NULL;
    const rrpb_engine_api_v1 *engine = NULL;
    const rrpb_generator_api_v1 *generator = NULL;
    const rrpb_meter_api_v1 *meter = NULL;
    const rrpb_timer_api_v1 *timer = NULL;
    const rrpb_slew_api_v1 *slew = NULL;
    const rrpb_tx_sequence_api_v1 *tx_sequence = NULL;
    const rrpb_control_api_v1 *control = NULL;
    const rrpb_logic_signal_api_v1 *logic_signal = NULL;
    const rrpb_pcm_multiport_api_v1_t *multiport = NULL;
    const rr_block_plugin_api_v1_t *runtime = NULL;
    const rrpb_module_descriptor *d;
    generation *gen;
    if (error) *error = NULL;
    if (!r || !path || !*path) { set_error(error, "Invalid arguments"); return false; }
    if (!g_module_supported()) { set_error(error, "Dynamic modules unsupported"); return false; }
    lib = g_module_open(path, G_MODULE_BIND_LOCAL);
    if (!lib) { set_error(error, g_module_error()); return false; }
    if (!g_module_symbol(lib, "rrpb_module_query", (gpointer *)&query) || !query) {
        set_error(error, "No rrpb_module_query symbol"); goto fail;
    }
    d = query();
    if (!d || d->size != sizeof(*d) ||
        d->abi_version != RRPB_MODULE_ABI_VERSION ||
        !d->abi_fingerprint ||
        strcmp(d->abi_fingerprint, RRPB_MODULE_ABI_FINGERPRINT) ||
        !d->module_id || !*d->module_id || !d->generation ||
        (!d->blocks && d->block_count)) {
        set_error(error, "Incompatible or malformed module descriptor"); goto fail;
    }
    for (size_t i = 0; i < d->block_count; i++) {
        if (!d->blocks[i].type_id || !*d->blocks[i].type_id) {
            set_error(error, "Module has empty block type ID"); goto fail;
        }
        for (size_t j = i + 1; j < d->block_count; j++)
            if (!strcmp(d->blocks[i].type_id, d->blocks[j].type_id)) {
                set_error(error, "Duplicate block type within module"); goto fail;
            }
    }
    /* Descriptor-only catalog modules have no processor entry point.
     * Executable modules must advertise exactly the same stable class IDs
     * through both interfaces. Never publish an inconsistent generation.
     */
    if (g_module_symbol(lib, "rr_block_plugin_entry_v1", (gpointer *)&entry)) {
        runtime = entry ? entry(RR_BLOCK_PLUGIN_ABI_VERSION) : NULL;
        if (!runtime || runtime->abi_version != RR_BLOCK_PLUGIN_ABI_VERSION ||
            runtime->struct_size != sizeof(*runtime) ||
            !runtime->provider_id || !*runtime->provider_id ||
            !runtime->classes || runtime->class_count != d->block_count ||
            !runtime->create || !runtime->process || !runtime->destroy ||
            !runtime->save_state || !runtime->load_state) {
            set_error(error, "Invalid executable processor ABI"); goto fail;
        }
        for (size_t i = 0; i < d->block_count; ++i) {
            const char *id = d->blocks[i].type_id;
            bool matched = false;
            for (uint32_t j = 0; j < runtime->class_count; ++j) {
                const rr_block_plugin_class_v1_t *klass = &runtime->classes[j];
                if (klass->type_id && !strcmp(id, klass->type_id)) {
                    if (matched || !klass->ports || !klass->port_count ||
                        !klass->rate_min || klass->rate_max < klass->rate_min) {
                        set_error(error, "Invalid processor class metadata"); goto fail;
                    }
                    /* Pin discovery must never publish a class whose
                     * schema includes unknown payloads, ambiguous IDs or
                     * a missing channel contract. Reject before loading. */
                    for (uint32_t k=0;k<klass->port_count;k++) {
                        const rr_block_plugin_port_v1_t *p=&klass->ports[k];
                        if (!p->id || !rrpb_pin_socket_id(p->id) || !p->channels ||
                            p->signal<RR_BLOCK_PLUGIN_PCM_F32 ||
                            p->signal>RR_BLOCK_PLUGIN_BOOLEAN) {
                            set_error(error,"Invalid processor pin descriptor"); goto fail;
                        }
                        for (uint32_t n=k+1;n<klass->port_count;n++)
                            if (klass->ports[n].id &&
                                rrpb_pin_socket_id(p->id)==
                                rrpb_pin_socket_id(klass->ports[n].id)) {
                                set_error(error,"Duplicate or colliding processor socket ID"); goto fail;
                            }
                    }
                    matched = true;
                }
            }
            if (!matched) {
                set_error(error, "Runtime class IDs differ from catalog"); goto fail;
            }
        }
    }
    if (g_module_symbol(lib,"rrpb_control_entry_v1",(gpointer *)&control_entry)) {
        control = control_entry ? control_entry(RRPB_CONTROL_ABI_VERSION) : NULL;
        if (!control || control->size != sizeof(*control) ||
            control->abi_version != RRPB_CONTROL_ABI_VERSION ||
            !control->provider_id || strcmp(control->provider_id,d->module_id) ||
            !control->classes || control->class_count != d->block_count ||
            !control->evaluate) {
            set_error(error,"Invalid headless control ABI"); goto fail;
        }
        for (size_t i=0; i<d->block_count; i++) {
            bool matched=false;
            for (uint32_t j=0; j<control->class_count; j++) {
                const rrpb_control_class_v1 *c=&control->classes[j];
                if (!c->type_id || strcmp(c->type_id,d->blocks[i].type_id))
                    continue;
                if (matched || !c->output_port || !*c->output_port ||
                    (c->input_count && !c->input_ports) || c->input_count>64) {
                    set_error(error,"Invalid control class or port schema"); goto fail;
                }
                for (uint32_t k=0; k<c->input_count; k++) {
                    if (!c->input_ports[k] || !*c->input_ports[k]) {
                        set_error(error,"Empty control input pin ID"); goto fail;
                    }
                    for (uint32_t n=k+1; n<c->input_count; n++)
                        if (!strcmp(c->input_ports[k],c->input_ports[n])) {
                            set_error(error,"Duplicate control input pin ID"); goto fail;
                        }
                }
                matched=true;
            }
            if(!matched) {
                set_error(error,"Control class IDs differ from catalog"); goto fail;
            }
        }
    }
    if (g_module_symbol(lib, "rrpb_logic_signal_entry_v1",
                        (gpointer *)&signal_entry)) {
        logic_signal=signal_entry ?
            signal_entry(RRPB_LOGIC_SIGNAL_ABI_VERSION) : NULL;
        if (!logic_signal || logic_signal->size != sizeof(*logic_signal) ||
            logic_signal->abi_version != RRPB_LOGIC_SIGNAL_ABI_VERSION ||
            !logic_signal->process || !logic_signal->process_smooth || !control) {
            set_error(error,"Invalid typed logic signal ABI"); goto fail;
        }
        for (size_t i=0;i<d->block_count;i++) {
            const char *id=d->blocks[i].type_id;
            if (strncmp(id,"gate:",5) && strcmp(id,"true") && strcmp(id,"false")) {
                set_error(error,"Typed logic API on non-logic module"); goto fail;
            }
        }
    }
    if (g_module_symbol(lib, "rrpb_pcm_multiport_entry_v1",
                        (gpointer *)&multiport_entry)) {
        multiport = multiport_entry ?
            multiport_entry(RRPB_PCM_MULTIPORT_ABI_VERSION) : NULL;
        if (!multiport ||
            multiport->abi_version != RRPB_PCM_MULTIPORT_ABI_VERSION ||
            multiport->struct_size != sizeof(*multiport) ||
            !multiport->provider_id || !*multiport->provider_id ||
            !multiport->classes ||
            multiport->class_count != d->block_count ||
            !multiport->create || !multiport->process ||
            !multiport->save_state || !multiport->load_state ||
            !multiport->destroy) {
            set_error(error,"Invalid multiport PCM runtime ABI"); goto fail;
        }
        for (size_t i=0;i<d->block_count;i++) {
            bool found=false;
            for (uint32_t j=0;j<multiport->class_count;j++) {
                const rrpb_pcm_multiport_class_v1_t *c=&multiport->classes[j];
                if (!c->type_id || strcmp(c->type_id,d->blocks[i].type_id))
                    continue;
                if (found || !c->ports || !c->port_count ||
                    !c->pcm_inputs || !c->pcm_outputs ||
                    c->pcm_inputs > RRPB_PCM_MULTIPORT_MAX ||
                    c->pcm_outputs > RRPB_PCM_MULTIPORT_MAX ||
                    !c->rate_min || c->rate_max < c->rate_min) {
                    set_error(error,"Invalid multiport class metadata"); goto fail;
                }
                uint32_t inputs=0,outputs=0;
                for (uint32_t k=0;k<c->port_count;k++) {
                    const rr_block_plugin_port_v1_t *p=&c->ports[k];
                    if (!p->id || !rrpb_pin_socket_id(p->id) || !p->channels ||
                        p->signal<RR_BLOCK_PLUGIN_PCM_F32 ||
                        p->signal>RR_BLOCK_PLUGIN_BOOLEAN) {
                        set_error(error,"Invalid multiport pin descriptor"); goto fail;
                    }
                    for (uint32_t n=k+1;n<c->port_count;n++)
                        if (c->ports[n].id &&
                            rrpb_pin_socket_id(p->id)==
                            rrpb_pin_socket_id(c->ports[n].id)) {
                            set_error(error,"Duplicate or colliding multiport socket ID"); goto fail;
                        }
                    if (p->signal==RR_BLOCK_PLUGIN_PCM_F32) {
                        if (p->channels!=1) {
                            set_error(error,"Multiport PCM channel mismatch"); goto fail;
                        }
                        if (p->output) outputs++; else inputs++;
                    }
                }
                if (inputs!=c->pcm_inputs || outputs!=c->pcm_outputs) {
                    set_error(error,"Multiport socket count mismatch"); goto fail;
                }
                found=true;
            }
            if (!found) {
                set_error(error,"Multiport runtime IDs differ from catalog"); goto fail;
            }
        }
    }
    if (g_module_symbol(lib,"rrpb_timer_entry_v1",(gpointer *)&timer_entry)) {
        timer=timer_entry ? timer_entry(RRPB_TIMER_ABI_VERSION) : NULL;
        if (!timer || timer->size!=sizeof(*timer) ||
            timer->abi_version!=RRPB_TIMER_ABI_VERSION ||
            !timer->provider_id || strcmp(timer->provider_id,d->module_id) ||
            !timer->reset || !timer->arm || !timer->tick) {
            set_error(error,"Invalid timer runtime ABI"); goto fail;
        }
        for (size_t i=0;i<d->block_count;i++) {
            if (strncmp(d->blocks[i].type_id,"timer:",6)) {
                set_error(error,"Timer runtime class ID mismatch"); goto fail;
            }
        }
    }
    if (g_module_symbol(lib,"rrpb_slew_entry_v1",(gpointer *)&slew_entry)) {
        slew=slew_entry ? slew_entry(RRPB_SLEW_ABI_VERSION) : NULL;
        if (!slew || slew->size!=sizeof(*slew) ||
            slew->abi_version!=RRPB_SLEW_ABI_VERSION ||
            !slew->provider_id || strcmp(slew->provider_id,d->module_id) ||
            !slew->type_id || !slew->input_port || !slew->output_port ||
            !slew->defaults || !slew->property_set ||
            !slew->configure || !slew->reset || !slew->step ||
            d->block_count!=1 ||
            strcmp(d->blocks[0].type_id,slew->type_id)) {
            set_error(error,"Invalid CV slew provider ABI"); goto fail;
        }
    }
    if (g_module_symbol(lib,"rrpb_tx_sequence_entry_v1",(gpointer *)&tx_sequence_entry)) {
        tx_sequence=tx_sequence_entry ?
            tx_sequence_entry(RRPB_TX_SEQUENCE_ABI_VERSION) : NULL;
        if (!tx_sequence || tx_sequence->size!=sizeof(*tx_sequence) ||
            tx_sequence->abi_version!=RRPB_TX_SEQUENCE_ABI_VERSION ||
            !tx_sequence->provider_id ||
            strcmp(tx_sequence->provider_id,d->module_id) ||
            !tx_sequence->type_id ||
            !tx_sequence->defaults || !tx_sequence->configure ||
            !tx_sequence->property_set || !tx_sequence->reset ||
            !tx_sequence->step || d->block_count!=1 ||
            strcmp(d->blocks[0].type_id,tx_sequence->type_id)) {
            set_error(error,"Invalid TX sequencing provider ABI"); goto fail;
        }
    }
    if (g_module_symbol(lib,"rrpb_meter_entry_v1",(gpointer *)&meter_entry)) {
        meter=meter_entry ? meter_entry(RRPB_METER_ABI_VERSION) : NULL;
        if (!meter || meter->size!=sizeof(*meter) ||
            meter->abi_version!=RRPB_METER_ABI_VERSION ||
            !meter->provider_id || strcmp(meter->provider_id,d->module_id) ||
            !meter->cv || !meter->pcm || !meter->pcm_s16) {
            set_error(error,"Invalid meter runtime ABI"); goto fail;
        }
        for (size_t i=0;i<d->block_count;i++)
            if (strncmp(d->blocks[i].type_id,"meter:",6)) {
                set_error(error,"Meter runtime class ID mismatch"); goto fail;
            }
    }
    if (g_module_symbol(lib,"rrpb_generator_entry_v1",
                        (gpointer *)&generator_entry)) {
        generator=generator_entry ?
            generator_entry(RRPB_GENERATOR_ABI_VERSION) : NULL;
        if (!generator || generator->size!=sizeof(*generator) ||
            generator->abi_version!=RRPB_GENERATOR_ABI_VERSION ||
            !generator->provider_id ||
            strcmp(generator->provider_id,d->module_id) ||
            !generator->create || !generator->configure ||
            !generator->render || !generator->save_state ||
            !generator->load_state || !generator->destroy ||
            !generator->supports) {
            set_error(error,"Invalid generator ABI"); goto fail;
        }
        for (size_t i=0;i<d->block_count;i++)
            if (!generator->supports(d->blocks[i].type_id)) {
                set_error(error,"Generator class ID mismatch"); goto fail;
            }
    }
    if (g_module_symbol(lib, "rrpb_switch_entry_v1", (gpointer *)&switch_entry)) {
        switch_api = switch_entry ? switch_entry(RRPB_SWITCH_ABI_VERSION) : NULL;
        if (!switch_api || switch_api->abi_version != RRPB_SWITCH_ABI_VERSION ||
            switch_api->size != sizeof(*switch_api) || !switch_api->classes ||
            switch_api->class_count != d->block_count ||
            !switch_api->negotiate || !switch_api->route) {
            set_error(error, "Invalid typed switch ABI"); goto fail;
        }
        for (size_t i = 0; i < d->block_count; i++) {
            unsigned found = 0;
            for (uint32_t j = 0; j < switch_api->class_count; j++) {
                const rrpb_switch_class *c = &switch_api->classes[j];
                if (!c->type_id || strcmp(c->type_id, d->blocks[i].type_id)) continue;
                if (!c->inputs || !c->outputs ||
                    c->inputs > RRPB_SWITCH_MAX || c->outputs > RRPB_SWITCH_MAX ||
                    (c->inputs != 1 && c->outputs != 1) ||
                    (c->ab && (c->inputs > 2 || c->outputs > 2 ||
                               (c->inputs == 1 && c->outputs == 1)))) {
                    set_error(error, "Invalid typed switch arity"); goto fail;
                }
                found++;
            }
            if (found != 1) {
                set_error(error, "Typed switch class IDs differ from catalog"); goto fail;
            }
        }
    }
    if (g_module_symbol(lib, "rrpb_engine_entry_v1", (gpointer *)&engine_entry)) {
        engine = engine_entry ? engine_entry(RRPB_ENGINE_ABI_VERSION) : NULL;
        if (!engine || engine->abi_version != RRPB_ENGINE_ABI_VERSION ||
            engine->size != sizeof(*engine) || !engine->provider_id ||
            strcmp(engine->provider_id, d->module_id)) {
            set_error(error, "Invalid native PCM engine ABI"); goto fail;
        }
#define RRPB_ENGINE_REQUIRED(ret, name, params, args) \
        if (!engine->name) { set_error(error, "Missing native PCM engine callback"); goto fail; }
        RRPB_ENGINE_FUNCTIONS(RRPB_ENGINE_REQUIRED, RRPB_ENGINE_REQUIRED)
#undef RRPB_ENGINE_REQUIRED
        const char *classes[] = {
            "rr-core:audio/mixer.mono", "rr-core:audio/mixer.stereo",
            "rr-core:audio/resampler", "rr-core:generator/oscillator"
        };
        if (d->block_count != G_N_ELEMENTS(classes)) {
            set_error(error, "Native PCM engine class count mismatch"); goto fail;
        }
        for (size_t i = 0; i < d->block_count; i++) {
            bool found = false;
            for (size_t j = 0; j < G_N_ELEMENTS(classes); j++)
                if (!strcmp(d->blocks[i].type_id, classes[j])) found = true;
            if (!found) {
                set_error(error, "Native PCM engine class ID mismatch"); goto fail;
            }
        }
    }
    if (g_module_symbol(lib, "rrpb_radio_dsp_entry_v1", (gpointer *)&radio_entry)) {
        radio = radio_entry ? radio_entry(RRPB_RADIO_DSP_ABI) : NULL;
        if (!radio || radio->size != sizeof(*radio) ||
            radio->abi_version != RRPB_RADIO_DSP_ABI ||
            !radio->classes || !radio->class_count ||
            radio->class_count != d->block_count ||
            !radio->create || !radio->process || !radio->reset ||
            !radio->set_number || !radio->destroy || runtime || multiport) {
            set_error(error, "Invalid radio DSP runtime ABI"); goto fail;
        }
        for (size_t i = 0; i < d->block_count; i++) {
            unsigned found = 0;
            for (uint32_t j = 0; j < radio->class_count; j++) {
                const rrpb_radio_class *k = &radio->classes[j];
                if (!k->type_id || strcmp(k->type_id, d->blocks[i].type_id)) continue;
                uint32_t in = rrpb_pin_socket_id(k->input_id);
                uint32_t out = rrpb_pin_socket_id(k->output_id);
                if (!in || !out || in == out ||
                    k->input_signal < RRPB_RADIO_REAL_IF || k->input_signal > RRPB_RADIO_AUDIO ||
                    k->output_signal < RRPB_RADIO_REAL_IF || k->output_signal > RRPB_RADIO_AUDIO ||
                    !k->input_rate_min || k->input_rate_max < k->input_rate_min ||
                    !k->output_rate_min || k->output_rate_max < k->output_rate_min) {
                    set_error(error, "Invalid radio DSP class format"); goto fail;
                }
                found++;
            }
            if (found != 1) {
                set_error(error, "Radio DSP class IDs differ from catalog"); goto fail;
            }
        }
    }
    g_mutex_lock(&r->lock);
    for (guint i = 0; i < r->generations->len; i++) {
        generation *old = g_ptr_array_index(r->generations, i);
        if (!strcmp(old->spec->module_id, d->module_id) &&
            old->spec->generation == d->generation) {
            g_mutex_unlock(&r->lock);
            set_error(error, "Module generation is already registered"); goto fail;
        }
        /* Multiple producers for one stable block ID are a configuration error. */
        if (strcmp(old->spec->module_id, d->module_id))
            for (size_t j = 0; j < old->spec->block_count; j++)
                for (size_t k = 0; k < d->block_count; k++)
                    if (!strcmp(old->spec->blocks[j].type_id, d->blocks[k].type_id)) {
                        g_mutex_unlock(&r->lock);
                        set_error(error, "Block type ID owned by another module"); goto fail;
                    }
    }
    /* Module callbacks must not re-enter the registry during init/shutdown. */
    if (d->init && !d->init(&r->host)) {
        g_mutex_unlock(&r->lock);
        set_error(error, "Module init rejected load"); goto fail;
    }
    gen = g_new0(generation, 1);
    gen->lib = lib;
    gen->spec = d;
    gen->runtime = runtime;
    gen->control = control;
    gen->logic_signal = logic_signal;
    gen->multiport = multiport;
    gen->radio = radio;
    gen->timer = timer;
    gen->slew = slew;
    gen->tx_sequence = tx_sequence;
    gen->meter = meter;
    gen->generator = generator;
    gen->engine = engine;
    gen->switch_api = switch_api;
    gen->path = g_strdup(path);
    g_ptr_array_add(r->generations, gen);
    g_mutex_unlock(&r->lock);
    return true;
fail:
    g_module_close(lib);
    return false;
}

/* Registration only: the graph owner must explicitly suspend and hand off
 * active instances before retiring an older generation. */
static unsigned registry_scan_prefix(rrpb_registry *r, const char *directory,
                                     const char *prefix, unsigned *rejected) {
    unsigned count = 0;
    if (rejected) *rejected = 0;
    if (!r || !directory || !g_path_is_absolute(directory) ||
        g_file_test(directory, G_FILE_TEST_IS_SYMLINK))
        return 0;
    GDir *dir = g_dir_open(directory, 0, NULL);
    if (!dir) return 0;
    const char *name;
    while ((name = g_dir_read_name(dir))) {
        if (!g_str_has_prefix(name, prefix)) continue;
        size_t length = strlen(name);
        const char *ext = "." G_MODULE_SUFFIX;
        size_t extlen = strlen(ext);
        if (length < 6 + 1 + 10 + extlen ||
            strcmp(name + length - extlen, ext)) continue;
        const char *end = name + length - extlen;
        const char *digits = end;
        while (digits > name && g_ascii_isdigit(digits[-1])) --digits;
        const size_t width = (size_t)(end - digits);
        /* Accept installed legacy generations and the expanded serial.
         * Descriptor/ABI validation below remains authoritative. */
        if ((width != 10 && width != 14) || digits <= name + 5 ||
            digits[-1] != '-') continue;
        char *path = g_build_filename(directory, name, NULL);
        if (g_file_test(path, G_FILE_TEST_IS_SYMLINK) ||
            !g_file_test(path, G_FILE_TEST_IS_REGULAR)) {
            g_free(path);
            continue;
        }
        bool already = false;
        g_mutex_lock(&r->lock);
        for (guint i = 0; i < r->generations->len; i++) {
            const generation *g = g_ptr_array_index(r->generations, i);
            if (!strcmp(g->path, path)) { already = true; break; }
        }
        g_mutex_unlock(&r->lock);
        if (!already) {
            char *error = NULL;
            if (rrpb_registry_load(r, path, &error)) {
                count++;
            } else {
                if (rejected) ++*rejected;
                g_debug("Patchbay module rejected: %s: %s", path,
                        error ? error : "unknown loader error");
            }
            g_free(error);
        }
        g_free(path);
    }
    g_dir_close(dir);
    return count;
}

unsigned rrpb_registry_scan(rrpb_registry *r, const char *directory,
                            unsigned *rejected) {
    return registry_scan_prefix(r, directory, "rrpb-", rejected);
}

/* The compatibility ABI passes opaque engine handles directly, including
 * batches spanning multiple engines. Until worker state is migratable,
 * pin one selected generation for the entire process. Do not let another
 * registry scan silently replace a table underneath these handles. */
static GOnce engine_default_once = G_ONCE_INIT;
static rrpb_registry *engine_default_registry;
static rrpb_lease *engine_default_lease;
static gpointer engine_default_init(gpointer directory) {
    rrpb_registry *registry = rrpb_registry_new(NULL);
    unsigned loaded = 0, rejected = 0;
    if (registry) {
        loaded = registry_scan_prefix(registry, directory, "rrpb-engine-", &rejected);
        rrpb_lease *lease = rrpb_registry_acquire(registry, "rr-core:audio/mixer.mono");
        const rrpb_engine_api_v1 *api = rrpb_lease_engine(lease);
        if (api) {
            engine_default_registry = registry;
            engine_default_lease = lease;
            return (gpointer)api;
        }
        rrpb_lease_release(lease);
        rrpb_registry_free(registry);
    }
    g_warning("RustyRig native PCM engine unavailable; mixer and resampler execution disabled "
              "(module directory: %s; registered: %u; rejected: %u)",
              directory ? (const char *)directory : "(unset)", loaded, rejected);
    return NULL;
}
const rrpb_engine_api_v1 *rrpb_engine_default(const char *directory) {
    return g_once(&engine_default_once, engine_default_init, (gpointer)directory);
}

size_t rrpb_registry_catalog(rrpb_registry *r,
                             rrpb_catalog_entry *out, size_t capacity) {
    if (!r || (!out && capacity)) return 0;
    size_t count=0;
    g_mutex_lock(&r->lock);
    for (guint i=0;i<r->generations->len;i++) {
        const generation *g=g_ptr_array_index(r->generations,i);
        for (size_t j=0;j<g->spec->block_count;j++) {
            const rrpb_block_descriptor *b=&g->spec->blocks[j];
            bool newer=false;
            for (guint k=0;k<r->generations->len && !newer;k++) {
                const generation *h=g_ptr_array_index(r->generations,k);
                if(h==g || h->spec->generation<=g->spec->generation)continue;
                for(size_t n=0;n<h->spec->block_count;n++)
                    if(!strcmp(b->type_id,h->spec->blocks[n].type_id)) {
                        newer=true;
                        break;
                    }
            }
            if(newer)continue;
            if(count<capacity) {
                rrpb_catalog_entry *entry=&out[count];
                memset(entry,0,sizeof(*entry));
                g_strlcpy(entry->type_id,b->type_id,sizeof(entry->type_id));
                g_strlcpy(entry->label,b->label ? b->label : "",
                          sizeof(entry->label));
                g_strlcpy(entry->category,b->category ? b->category : "",
                          sizeof(entry->category));
                g_strlcpy(entry->module_id,g->spec->module_id,
                          sizeof(entry->module_id));
                entry->generation=g->spec->generation;
                entry->pcm_runtime=g->runtime != NULL || g->multiport != NULL || g->engine != NULL;
                entry->control_runtime=g->control != NULL;
            }
            count++;
        }
    }
    g_mutex_unlock(&r->lock);
    return count;
}

rrpb_lease *rrpb_registry_acquire(rrpb_registry *r, const char *type_id) {
    generation *best = NULL;
    const rrpb_block_descriptor *block = NULL;
    rrpb_lease *lease = NULL;
    if (!r || !type_id) return NULL;
    g_mutex_lock(&r->lock);
    for (guint i = 0; i < r->generations->len; i++) {
        generation *g = g_ptr_array_index(r->generations, i);
        for (size_t j = 0; j < g->spec->block_count; j++)
            if (!strcmp(type_id, g->spec->blocks[j].type_id) &&
                (!best || g->spec->generation > best->spec->generation)) {
                best = g;
                block = &g->spec->blocks[j];
            }
    }
    if (best) {
        best->leases++;
        lease = g_new(rrpb_lease, 1);
        lease->registry = r;
        lease->gen = best;
        lease->block = block;
    }
    g_mutex_unlock(&r->lock);
    return lease;
}
/* Stable FNV-1a over the provider-owned socket symbol. A collision
 * invalidates that class at load time; NEVER renumber based on order. */
uint32_t rrpb_pin_socket_id(const char *symbol) {
    if (!symbol || !*symbol) return 0;
    uint32_t hash=UINT32_C(2166136261);
    size_t length=0;
    for (const unsigned char *p=(const unsigned char *)symbol; *p; ++p) {
        if (++length>127u) return 0;
        hash^=(uint32_t)*p;
        hash*=UINT32_C(16777619);
    }
    return hash;
}
uint32_t rrpb_lease_capabilities(const rrpb_lease *l) {
    if(!l)return 0;
    const generation *g=l->gen;
    return (g->runtime ? RRPB_CAP_PROCESSOR : 0u) |
           (g->control ? RRPB_CAP_CONTROL : 0u) |
           (g->multiport ? RRPB_CAP_MULTIPORT : 0u) |
           (g->timer ? RRPB_CAP_TIMER : 0u) |
           (g->meter ? RRPB_CAP_METER : 0u) |
           (g->generator ? RRPB_CAP_GENERATOR : 0u) |
           (g->engine ? RRPB_CAP_ENGINE : 0u) |
           (g->switch_api ? RRPB_CAP_SWITCH : 0u) |
           (g->slew ? RRPB_CAP_SLEW : 0u) |
           (g->tx_sequence ? RRPB_CAP_TX_SEQUENCE : 0u) |
           (g->logic_signal ? RRPB_CAP_LOGIC_SIGNAL : 0u) |
           (g->radio ? RRPB_CAP_RADIO_DSP : 0u);
}
const rrpb_block_descriptor *rrpb_lease_block(const rrpb_lease *l) {
    return l ? l->block : NULL;
}
const rrpb_module_descriptor *rrpb_lease_module(const rrpb_lease *l) {
    return l ? l->gen->spec : NULL;
}
/* The v1 processor and multiport runtimes publish concrete pin metadata.
 * Never synthesize an ANY type or infer safety roles from strings. The
 * caller holds the generation lease while reading borrowed IDs. */
size_t rrpb_lease_pins(const rrpb_lease *l, rrpb_pin_info *out,
                       size_t capacity) {
    if (!l || !l->block) return 0;
    const rr_block_plugin_port_v1_t *ports=NULL;
    uint32_t count=0;
    const char *type=l->block->type_id;
    const rr_block_plugin_api_v1_t *runtime=l->gen->runtime;
    const rrpb_pcm_multiport_api_v1_t *multi=l->gen->multiport;
    for (uint32_t i=0;runtime && i<runtime->class_count;i++) {
        const rr_block_plugin_class_v1_t *cls=&runtime->classes[i];
        if (cls->type_id && !strcmp(cls->type_id,type)) {
            ports=cls->ports;count=cls->port_count;
            break;
        }
    }
    if (!ports)
        for (uint32_t i=0;multi && i<multi->class_count;i++) {
            const rrpb_pcm_multiport_class_v1_t *cls=&multi->classes[i];
            if (cls->type_id && !strcmp(cls->type_id,type)) {
                ports=cls->ports;count=cls->port_count;
                break;
            }
        }
    for (uint32_t i=0;ports && out && i<count && i<capacity;i++) {
        const rr_block_plugin_port_v1_t *p=&ports[i];
        uint32_t type_bit=0;
        switch (p->signal) {
            case RR_BLOCK_PLUGIN_PCM_F32: type_bit=1u<<3;break;
            case RR_BLOCK_PLUGIN_NUMBER: type_bit=1u<<2;break;
            case RR_BLOCK_PLUGIN_BOOLEAN: type_bit=1u<<1;break;
            default: break;
        }
        out[i]=(rrpb_pin_info){
            .id=p->id,.socket_id=rrpb_pin_socket_id(p->id),
            .accepted_types=type_bit,.role=0,
            .output=p->output,.channels=p->channels};
    }
    return ports ? count : 0;
}
const rrpb_radio_dsp_api *rrpb_lease_radio_dsp(const rrpb_lease *l) {
    return l ? l->gen->radio : NULL;
}
const rrpb_radio_class *rrpb_lease_radio_class(const rrpb_lease *l) {
    const rrpb_radio_dsp_api *api = rrpb_lease_radio_dsp(l);
    if (!api || !l->block) return NULL;
    for (uint32_t i = 0; i < api->class_count; i++)
        if (!strcmp(api->classes[i].type_id, l->block->type_id))
            return &api->classes[i];
    return NULL;
}
const rr_block_plugin_api_v1_t *rrpb_lease_runtime(const rrpb_lease *l) {
    return l ? l->gen->runtime : NULL;
}
const rrpb_pcm_multiport_api_v1_t *rrpb_lease_multiport(const rrpb_lease *l) {
    return l ? l->gen->multiport : NULL;
}
const rrpb_switch_api_v1 *rrpb_lease_switch(const rrpb_lease *l) {
    return l ? l->gen->switch_api : NULL;
}
const rrpb_engine_api_v1 *rrpb_lease_engine(const rrpb_lease *l) {
    return l ? l->gen->engine : NULL;
}
const rrpb_generator_api_v1 *rrpb_lease_generator(const rrpb_lease *l) {
    return l ? l->gen->generator : NULL;
}
const rrpb_meter_api_v1 *rrpb_lease_meter(const rrpb_lease *l) {
    return l ? l->gen->meter : NULL;
}
const rrpb_tx_sequence_api_v1 *rrpb_lease_tx_sequence(const rrpb_lease *l) {
    return l ? l->gen->tx_sequence : NULL;
}
const rrpb_slew_api_v1 *rrpb_lease_slew(const rrpb_lease *l) {
    return l ? l->gen->slew : NULL;
}
const rrpb_timer_api_v1 *rrpb_lease_timer(const rrpb_lease *l) {
    return l ? l->gen->timer : NULL;
}
const rrpb_control_api_v1 *rrpb_lease_control(const rrpb_lease *l) {
    return l ? l->gen->control : NULL;
}
const rrpb_logic_signal_api_v1 *rrpb_lease_logic_signal(const rrpb_lease *l) {
    return l ? l->gen->logic_signal : NULL;
}
void rrpb_lease_release(rrpb_lease *l) {
    if (!l) return;
    g_mutex_lock(&l->registry->lock);
    g_assert(l->gen->leases != 0);
    l->gen->leases--;
    g_mutex_unlock(&l->registry->lock);
    g_free(l);
}
unsigned rrpb_registry_collect(rrpb_registry *r) {
    unsigned removed = 0;
    if (!r) return 0;
    g_mutex_lock(&r->lock);
    for (guint i = 0; i < r->generations->len;) {
        generation *g = g_ptr_array_index(r->generations, i);
        bool superseded = false;
        for (guint j = 0; j < r->generations->len; j++) {
            generation *newer = g_ptr_array_index(r->generations, j);
            if (newer != g &&
                !strcmp(newer->spec->module_id, g->spec->module_id) &&
                newer->spec->generation > g->spec->generation) {
                superseded = true;
                break;
            }
        }
        if (!superseded || g->leases ||
            (g->spec->can_unload && !g->spec->can_unload()) ||
            (g->runtime && g->runtime->can_unload && !g->runtime->can_unload()) ||
            (g->multiport && g->multiport->can_unload &&
             !g->multiport->can_unload())) {
            i++;
            continue;
        }
        g_ptr_array_remove_index(r->generations, i);
        dispose_generation(g);
        removed++;
    }
    g_mutex_unlock(&r->lock);
    return removed;
}
void rrpb_registry_free(rrpb_registry *r) {
    if (!r) return;
    g_mutex_lock(&r->lock);
    /* A registry with live leases must NOT be destroyed. */
    for (guint i = 0; i < r->generations->len; i++) {
        generation *g = g_ptr_array_index(r->generations, i);
        if (g->leases) {
            g_mutex_unlock(&r->lock);
            g_warning("Patchbay registry still has live module leases; retaining it");
            return;
        }
        if ((g->spec->can_unload && !g->spec->can_unload()) ||
            (g->runtime && g->runtime->can_unload && !g->runtime->can_unload()) ||
            (g->multiport && g->multiport->can_unload &&
             !g->multiport->can_unload())) {
            g_mutex_unlock(&r->lock);
            g_warning("Patchbay module refuses unload; retaining registry");
            return;
        }
    }
    for (guint i = 0; i < r->generations->len; i++)
        dispose_generation(g_ptr_array_index(r->generations, i));
    g_ptr_array_free(r->generations, TRUE);
    g_mutex_unlock(&r->lock);
    g_mutex_clear(&r->lock);
    g_free(r);
}
