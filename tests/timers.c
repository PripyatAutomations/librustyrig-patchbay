/* SPDX-License-Identifier: MIT */
#include <rrpb/loader.h>
#include <glib.h>
#include <gmodule.h>
#include <limits.h>
#include <stdio.h>
int main(int argc,char **argv) {
    g_assert_cmpint(argc,==,2);
    GModule *m=g_module_open(argv[1],G_MODULE_BIND_LOCAL);
    g_assert_nonnull(m);
    rrpb_timer_entry_v1_fn entry=NULL;
    g_assert_true(g_module_symbol(m,"rrpb_timer_entry_v1",(gpointer *)&entry));
    const rrpb_timer_api_v1 *api=entry(RRPB_TIMER_ABI_VERSION);
    g_assert_nonnull(api);
    g_assert_cmpstr(api->provider_id,==,"rrpb.timers");
    g_assert_null(entry(999));
    rrpb_timer_state_v1 s;
    bool fired=false;
    g_assert_true(api->reset("timer:delay",&s));
    g_assert_true(api->arm("timer:delay",&s,150,0));
    g_assert_true(api->tick("timer:delay",&s,149,&fired));
    g_assert_false(fired);
    g_assert_true(api->tick("timer:delay",&s,150,&fired));
    g_assert_true(fired);
    g_assert_true(api->tick("timer:delay",&s,999,&fired));
    g_assert_false(fired);
    g_assert_cmpuint(s.fires,==,1);
    g_assert_true(api->reset("timer:repeat",&s));
    g_assert_true(api->arm("timer:repeat",&s,100,10));
    g_assert_true(api->tick("timer:repeat",&s,135,&fired));
    g_assert_true(fired);
    g_assert_cmpint(s.next_ms,==,140);
    g_assert_true(api->tick("timer:repeat",&s,139,&fired));
    g_assert_false(fired);
    g_assert_true(api->tick("timer:repeat",&s,140,&fired));
    g_assert_true(fired);
    g_assert_cmpint(s.next_ms,==,150);
    g_assert_false(api->arm("timer:repeat",&s,0,0));
    g_assert_true(api->reset("timer:solar",&s));
    g_assert_true(api->arm("timer:solar",&s,1700000000000LL,0));
    g_assert_true(api->tick("timer:solar",&s,1700000000000LL,&fired));
    g_assert_true(fired);
    /* Reject overflowing repeat deadlines before publishing an event. */
    g_assert_true(api->reset("timer:repeat",&s));
    g_assert_true(api->arm("timer:repeat",&s,INT64_MAX-1,10));
    g_assert_false(api->tick("timer:repeat",&s,INT64_MAX-1,&fired));
    g_assert_cmpuint(s.fires,==,0);
    g_assert_false(api->reset("timer:missing",&s));
    g_module_close(m);
    rrpb_registry *reg=rrpb_registry_new(NULL);
    g_assert_nonnull(reg);
    char *error=NULL;
    g_assert_true(rrpb_registry_load(reg,argv[1],&error));
    rrpb_lease *lease=rrpb_registry_acquire(reg,"timer:repeat");
    g_assert_nonnull(lease);
    g_assert_nonnull(rrpb_lease_timer(lease));
    g_assert_null(rrpb_lease_control(lease));
    g_assert_null(rrpb_lease_multiport(lease));
    rrpb_lease_release(lease);
    rrpb_registry_free(reg);
    puts("PASS: standalone timer deadlines, repeat coalescing, calendar and overflow");
    return 0;
}
