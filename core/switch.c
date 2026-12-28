/* SPDX-License-Identifier: GPL-2.0-only */
#include <rrpb/loader.h>
#include <string.h>

bool rrpb_switch_forward(const rrpb_lease *lease,
                         const rrpb_switch_contract *inputs,uint32_t count,
                         unsigned input,unsigned selected,bool *select_b,
                         const rrpb_switch_contract *arrival,
                         const void *payload,size_t bytes,
                         rrpb_switch_emit_fn emit,void *user,uint32_t *emitted) {
   if (!emitted) return false;
   *emitted=0;
   if (!lease || !inputs || !count || count>RRPB_SWITCH_MAX ||
       !input || input>count || !select_b || !arrival ||
       !payload || !bytes || !emit) return false;
   const rrpb_switch_contract *bound=&inputs[input-1];
   if (!bound->signal || arrival->signal!=bound->signal ||
       arrival->format!=bound->format || arrival->rate!=bound->rate ||
       arrival->channels!=bound->channels) return false;
   const rrpb_switch_api_v1 *api=rrpb_lease_switch(lease);
   const rrpb_block_descriptor *block=rrpb_lease_block(lease);
   if (!api || !block) return false;
   rrpb_switch_plan plan={0};
   if (!api->route(block->type_id,inputs,count,UINT32_C(1)<<(input-1),
                   selected,*select_b,&plan)) return false;
   /* Verify the provider's plan before making any downstream call. */
   const rrpb_switch_class *c=NULL;
   for (uint32_t i=0;i<api->class_count;i++) {
      const rrpb_switch_class *candidate=&api->classes[i];
      /* The loader validates unique IDs; a lease points to its own class. */
      if (!strcmp(candidate->type_id,block->type_id)) { c=candidate; break; }
   }
   if (!c || !c->outputs || c->outputs>RRPB_SWITCH_MAX ||
       c->inputs!=count || (plan.active & ~((UINT32_C(1)<<c->outputs)-1u)) ||
       plan.contract.signal!=arrival->signal ||
       plan.contract.format!=arrival->format ||
       plan.contract.rate!=arrival->rate ||
       plan.contract.channels!=arrival->channels) return false;
   for (unsigned i=0;i<c->outputs;i++) {
      const bool active=(plan.active & (UINT32_C(1)<<i))!=0;
      if (plan.source[i]!=(active?input:0u)) return false;
   }
   *select_b=plan.select_b;
   for (unsigned i=0;i<c->outputs;i++) {
      if (!(plan.active & (UINT32_C(1)<<i))) continue;
      if (!emit(i+1,&plan.contract,payload,bytes,user)) return false;
      *emitted|=UINT32_C(1)<<i;
   }
   return true;
}
