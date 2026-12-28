/* SPDX-License-Identifier: MIT */
#include <rrpb/provenance.h>
#include <assert.h>
#include <string.h>
#define E(n,p) (rrpb_provenance_endpoint){n,p}
int main(void) {
    const rrpb_provenance_origin roots[]={
      {E("rig/A","vfo-a"),"rig-A-vfo",7074000},
      {E("rig/B","vfo-a"),"rig-B-vfo",14074000}
    };
    const rrpb_provenance_edge routes[]={
      {E("rig/A","vfo-a"),E("rx-A","out")},
      {E("rx-A","out"),E("trunk/A","in")},
      {E("trunk/A","in"),E("trunk/B","out")},
      {E("trunk/B","out"),E("ic/outer","input")},
      {E("ic/outer","input"),E("ic/inner","input")},
      {E("ic/inner","input"),E("filter","in")},
      {E("filter","in"),E("filter","out")},
      {E("filter","out"),E("modem","rx")}
    };
    rrpb_provenance_result r=rrpb_provenance_trace(routes,8,roots,2,E("modem","rx"),0);
    assert(r.status==RRPB_PROVENANCE_UNIQUE && r.dial_hz==7074000);
    assert(!strcmp(r.vfo_id,"rig-A-vfo"));
    assert(r.visited==9);
    assert(rrpb_provenance_trace(routes,8,roots,2,E("no","input"),0).status==RRPB_PROVENANCE_UNRESOLVED);
    rrpb_provenance_edge mix[10];
    memcpy(mix,routes,sizeof(routes));
    mix[8]=(rrpb_provenance_edge){E("rig/B","vfo-a"),E("filter","out")};
    assert(rrpb_provenance_trace(mix,9,roots,2,E("modem","rx"),0).status==RRPB_PROVENANCE_AMBIGUOUS);
    mix[8]=(rrpb_provenance_edge){E("unknown","out"),E("filter","out")};
    r=rrpb_provenance_trace(mix,9,roots,2,E("modem","rx"),0);
    assert(r.status==RRPB_PROVENANCE_UNRESOLVED && r.unresolved_leaves==1);
    mix[8]=(rrpb_provenance_edge){E("modem","rx"),E("rx-A","out")};
    assert(rrpb_provenance_trace(mix,9,roots,2,E("modem","rx"),0).status==RRPB_PROVENANCE_CYCLE);
    assert(rrpb_provenance_trace(routes,8,roots,2,E("modem","rx"),3).status==RRPB_PROVENANCE_LIMIT);
    assert(rrpb_provenance_trace(NULL,1,roots,2,E("modem","rx"),0).status==RRPB_PROVENANCE_INVALID);
    const rrpb_provenance_origin blank[]={{E("rig/A","vfo-a"),"rig-A-vfo",0}};
    r=rrpb_provenance_trace(routes,8,blank,1,E("modem","rx"),0);
    assert(r.status==RRPB_PROVENANCE_UNIQUE && r.dial_hz==0);
    return 0;
}
