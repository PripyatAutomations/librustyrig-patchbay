/* SPDX-License-Identifier: MIT */
#include <rrpb/logic.signal.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
/* Link directly against the logic module to exercise its exported ABI,
 * without GTK or host routing services. */
static bool gate(const rrpb_logic_signal_api_v1 *api, const char *kind,
                 const double *cv, unsigned n,
                 const rrpb_logic_signal_input *in,
                 rrpb_logic_signal_output *out) {
    return api->process(kind,cv,n,in,out);
}
int main(void) {
    const rrpb_logic_signal_api_v1 *api=
        rrpb_logic_signal_entry_v1(RRPB_LOGIC_SIGNAL_ABI_VERSION);
    assert(api && api->size>=sizeof(*api) && api->process);
    assert(!rrpb_logic_signal_entry_v1(100));
    float pcm[]={0.5f,-0.5f,0.25f,-0.25f}, dst[4]={3,3,3,3};
    rrpb_logic_signal_input in={
        RRPB_LOGIC_PCM_F32,2,2,pcm,sizeof(pcm),true};
    rrpb_logic_signal_output out={dst,sizeof(dst),0,false};
    const double high[]={10}, low[]={0}, mixed[]={10,0};
    assert(gate(api,"gate:AND",high,1,&in,&out));
    assert(out.valid && out.bytes==sizeof(dst) && !memcmp(dst,pcm,sizeof(dst)));
    assert(gate(api,"gate:AND",low,1,&in,&out));
    assert(out.valid && out.bytes==sizeof(dst));
    for(unsigned i=0;i<4;i++)assert(dst[i]==0.);
    assert(gate(api,"gate:OR",mixed,2,&in,&out));
    assert(!memcmp(dst,pcm,sizeof(dst)));
    assert(gate(api,"gate:AND",mixed,2,&in,&out));
    for(unsigned i=0;i<4;i++)assert(dst[i]==0.);
    assert(gate(api,"gate:NOT",low,1,&in,&out));
    assert(!memcmp(dst,pcm,sizeof(dst)));
    assert(gate(api,"gate:NOT",high,1,&in,&out));
    for(unsigned i=0;i<4;i++)assert(dst[i]==0.);
    assert(gate(api,"gate:XOR",mixed,2,&in,&out));
    assert(!memcmp(dst,pcm,sizeof(dst)));
    assert(gate(api,"gate:NAND",high,1,&in,&out));
    for(unsigned i=0;i<4;i++)assert(dst[i]==0.);
    assert(gate(api,"gate:NAND",low,1,&in,&out));
    assert(!memcmp(dst,pcm,sizeof(dst)));
    assert(gate(api,"gate:NOR",high,1,&in,&out));
    for(unsigned i=0;i<4;i++)assert(dst[i]==0.);
    assert(gate(api,"gate:XNOR",mixed,2,&in,&out));
    for(unsigned i=0;i<4;i++)assert(dst[i]==0.);
    assert(!gate(api,"gate:AND",NULL,1,&in,&out));
    assert(!out.valid && out.bytes==0);
    assert(!gate(api,"gate:NOT",(double[]){NAN},1,&in,&out));
    assert(!out.valid);
    assert(!gate(api,"gate:NOT",mixed,2,&in,&out));
    assert(!gate(api,"gate:UNKNOWN",high,1,&in,&out));
    in.bytes--;
    assert(!gate(api,"gate:AND",high,1,&in,&out));
    in.bytes++;
    out.capacity=sizeof(dst)-1;
    assert(!gate(api,"gate:AND",high,1,&in,&out));
    out.capacity=sizeof(dst);
    /* IQ payload remains a whole pair, not per-sample logic. */
    in.type=RRPB_LOGIC_IQ_F32;
    assert(gate(api,"gate:AND",high,1,&in,&out));
    assert(!memcmp(dst,pcm,sizeof(dst)));
    /* Events are forwarded unchanged or suppressed, not zero-padded. */
    const char event[]="decoded";
    char event_out[sizeof(event)]={0};
    in=(rrpb_logic_signal_input){RRPB_LOGIC_EVENT,1,1,event,sizeof(event),true};
    out=(rrpb_logic_signal_output){event_out,sizeof(event_out),0,false};
    assert(gate(api,"gate:AND",low,1,&in,&out));
    assert(!out.valid && out.bytes==0);
    assert(gate(api,"gate:AND",high,1,&in,&out));
    assert(out.valid && out.bytes==sizeof(event));
    assert(!memcmp(event_out,event,sizeof(event)));
    puts("PASS: polymorphic logic gate signal processing");
    return 0;
}
