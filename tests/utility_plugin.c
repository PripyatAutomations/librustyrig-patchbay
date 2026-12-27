// SPDX-License-Identifier: GPL-2.0-only
#include <rrpb/block.runtime.h>
#include <gmodule.h>
#include <assert.h>
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv) {
   assert((argc==2 || argc==3) && g_module_supported());
   unsigned expected=argc==3?(unsigned)atoi(argv[2]):4;
   GModule *m=g_module_open(argv[1],G_MODULE_BIND_LOCAL);
   if(!m) { fprintf(stderr,"%s\n",g_module_error()); return 1; }
   rr_block_plugin_entry_v1_fn entry=NULL;
   assert(g_module_symbol(m,"rr_block_plugin_entry_v1",(gpointer*)&entry));
   assert(entry && entry(99)==NULL);
   const rr_block_plugin_api_v1_t *api=entry(RR_BLOCK_PLUGIN_ABI_VERSION);
   assert(api && api->abi_version==1 && api->struct_size==sizeof(*api));
   assert(api->class_count==expected && api->create && api->process &&
          api->save_state && api->load_state && api->destroy);
   for(uint32_t i=0;i<api->class_count;i++) {
      const rr_block_plugin_class_v1_t *klass=&api->classes[i];
      rr_block_plugin_instance_v1_t spec={"test.utility.1",16000,1};
      void *old=api->create(klass->type_id,&spec);
      void *fresh=api->create(klass->type_id,&spec);
      assert(old && fresh);
      if (!strcmp(api->provider_id, "rrpb:filters")) {
         double hz=0.,q=0.;
         assert(api->set_number(old,"frequency_hz",2400.));
         assert(api->set_number(old,"q",1.25));
         assert(api->get_number(old,"frequency_hz",&hz) && hz==2400.);
         assert(api->get_number(old,"q",&q) && q==1.25);
         assert(!api->set_number(old,"q",-1.));
         assert(!api->set_number(old,"frequency_hz",NAN));
         assert(api->set_number(old,"reset",1.));
         assert(api->get_number(old,"frequency_hz",&hz) && hz==2400.);
         assert(api->get_number(old,"q",&q) && q==1.25);
      }
      if (!strcmp(klass->type_id,"rr-core:audio/squelch") ||
          !strcmp(klass->type_id,"rr-core:audio/cng")) {
         double result=0.;
         assert(api->set_number(old,"adaptive",1.));
         assert(api->set_number(old,"offset_db",20.));
         assert(api->set_number(old,"comfort",0.));
         assert(api->get_number(old,"adaptive",&result) && result==1.);
         assert(api->get_number(old,"offset_db",&result) && result==20.);
         assert(api->get_number(old,"comfort",&result) && result==0.);
         assert(!api->set_number(old,"offset_db",100.));
         if (!strcmp(klass->type_id,"rr-core:audio/squelch")) {
            assert(api->set_number(old,"squelch_threshold",.45));
            assert(api->get_number(old,"squelch_threshold",&result) &&
                   fabs(result-.45)<.00001);
         } else {
            assert(api->set_number(old,"level_db",-45.));
            assert(api->get_number(old,"level_db",&result) && result==-45.);
         }
      }
      float in[320]={0},out[320]={0};
      for(size_t k=0;k<320;k++) in[k]=.1f*sinf((float)k*.05f);
      assert(api->process(old,in,out,320,.5f));
      for(size_t k=0;k<320;k++) assert(isfinite(out[k]));
      uint8_t buf[RR_BLOCK_PLUGIN_MAX_STATE_BYTES];
      rr_block_plugin_state_v1_t state={.bytes=buf,.capacity=sizeof(buf)};
      assert(api->save_state(old,&state));
      assert(state.format_version && state.length && state.length<=sizeof(buf));
      assert(api->load_state(fresh,&state));
      assert(api->process(fresh,in,out,320,.5f));
      for(size_t k=0;k<320;k++) assert(isfinite(out[k]));
      api->destroy(old);api->destroy(fresh);
   }
   assert(g_module_close(m));
   puts("PASS: four utility providers load, process and restore state");
   return 0;
}
