/* SPDX-License-Identifier: MIT */
#include <rrpb/band.selector.h>
#include <assert.h>
#include <math.h>
#include <string.h>

int main(void) {
    const rrpb_band_selector_api_v1 *api=
        rrpb_band_selector_entry_v1(RRPB_BAND_SELECTOR_ABI_VERSION);
    assert(api && api->size==sizeof(*api));
    assert(api->output_count==8);
    assert(!strcmp(api->frequency_input,"FREQUENCY"));
    assert(!strcmp(api->outputs[0],"BAND1"));
    assert(!strcmp(api->outputs[7],"BAND8"));
    rrpb_band_range_v1 ranges[8]={
        {3500000,4000000}, {7000000,7300000},
        {10000000,10200000}, {14000000,14350000},
        {18068000,18168000}, {21000000,21450000},
        {24890000,24990000}, {28000000,29700000}
    };
    double out[8];
    assert(api->evaluate(7100000,ranges,8,out,8));
    for (unsigned i=0;i<8;i++)
        assert(out[i]==(i==1?10.:0.));
    /* End-exclusive boundaries and unmatched frequencies deassert all. */
    assert(api->evaluate(7300000,ranges,8,out,8));
    for (unsigned i=0;i<8;i++)
        assert(out[i]==0.);
    assert(api->evaluate(14000000,ranges,8,out,8));
    assert(out[3]==10.);
    assert(!api->evaluate(NAN,ranges,8,out,8));
    for (unsigned i=0;i<8;i++)
        assert(out[i]==0.);
    assert(!api->evaluate(7100000,ranges,7,out,8));
    assert(!api->evaluate(7100000,ranges,8,out,7));
    ranges[2]=(rrpb_band_range_v1){7100000,7150000};
    assert(!api->evaluate(7100000,ranges,8,out,8));
    for (unsigned i=0;i<8;i++)
        assert(out[i]==0.);
    ranges[2]=(rrpb_band_range_v1){0,0};
    assert(api->evaluate(10100000,ranges,8,out,8));
    for (unsigned i=0;i<8;i++)
        assert(out[i]==0.);
    ranges[2]=(rrpb_band_range_v1){0,10200000};
    assert(!api->evaluate(10100000,ranges,8,out,8));
    assert(!rrpb_band_selector_entry_v1(12345));
    return 0;
}
