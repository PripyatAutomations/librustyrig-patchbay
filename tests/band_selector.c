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
    /* New variable-width selector: pin identities remain BANDn while
     * count changes, and the final cutoff remains end-exclusive. */
    const rrpb_band_selector_api_v2 *flex=
        rrpb_band_selector_entry_v2(RRPB_BAND_SELECTOR_ABI_VERSION_2);
    assert(flex && flex->size==sizeof(*flex));
    assert(flex->min_outputs==1 && flex->max_outputs==32);
    assert(!strcmp(flex->type_id,"rr-core:control/band-selector"));
    char pin[16];
    assert(flex->output_name(1,3,pin,sizeof(pin)) && !strcmp(pin,"BAND1"));
    assert(flex->output_name(3,3,pin,sizeof(pin)) && !strcmp(pin,"BAND3"));
    assert(!flex->output_name(4,3,pin,sizeof(pin)));
    assert(flex->output_name(32,32,pin,sizeof(pin)) && !strcmp(pin,"BAND32"));
    assert(!flex->output_name(1,33,pin,sizeof(pin)));
    assert(!flex->output_name(1,3,pin,3));
    rrpb_band_range_v1 custom[3]={
        {1000000,2000000}, {2000000,3000000}, {4000000,5000000}
    };
    assert(flex->evaluate(2000000,custom,3,out,8));
    assert(out[0]==0. && out[1]==10. && out[2]==0.);
    assert(flex->evaluate(3000000,custom,3,out,8));
    assert(out[0]==0. && out[1]==0. && out[2]==0.);
    custom[2].start_hz=2500000;
    assert(!flex->evaluate(2600000,custom,3,out,8));
    assert(out[0]==0. && out[1]==0. && out[2]==0.);
    custom[2].start_hz=4000000;
    assert(!flex->evaluate(NAN,custom,3,out,8));
    assert(!flex->evaluate(1500000,custom,0,out,8));
    assert(!flex->evaluate(1500000,custom,33,out,8));
    assert(!flex->evaluate(1500000,custom,3,out,2));
    assert(!rrpb_band_selector_entry_v2(1));
    assert(!rrpb_band_selector_entry_v1(12345));
    /* A property inspector can enumerate stable count/cutoff/label keys. */
    const rrpb_band_selector_api_v3 *v3=
        rrpb_band_selector_entry_v3(RRPB_BAND_SELECTOR_ABI_VERSION_3);
    assert(v3 && v3->min_bands==1 && v3->max_bands==32);
    assert(v3->property_count(2)==7);
    assert(v3->property_count(0)==0);
    rrpb_band_property_v3 p={0};
    assert(v3->property_at(2,0,&p) &&
           !strcmp(p.key,"band_count") &&
           p.kind==RRPB_BAND_PROPERTY_COUNT);
    assert(v3->property_at(2,4,&p) &&
           !strcmp(p.key,"band.2.low_hz") &&
           p.band==2 && p.kind==RRPB_BAND_PROPERTY_LOW_HZ);
    assert(v3->property_at(2,6,&p) &&
           !strcmp(p.key,"band.2.label"));
    assert(!v3->property_at(2,7,&p));

    rrpb_band_config_v3 config={.band_count=2};
    config.bands[0].low_hz=3500000;
    config.bands[0].high_hz=4000000;
    strcpy(config.bands[0].label,"80m");
    config.bands[1].low_hz=7000000;
    config.bands[1].high_hz=7300000;
    strcpy(config.bands[1].label,"40m");
    assert(v3->validate(&config));
    assert(v3->evaluate(7100000,&config,out,8));
    assert(out[0]==0. && out[1]==10.);
    assert(v3->evaluate(7300000,&config,out,8));
    assert(out[0]==0. && out[1]==0.);
    config.bands[1].low_hz=3900000;
    assert(!v3->validate(&config));
    assert(!v3->evaluate(3900000,&config,out,8));
    assert(out[0]==0. && out[1]==0.);
    config.bands[1].low_hz=7000000;
    memset(config.bands[1].label,'x',sizeof(config.bands[1].label));
    assert(!v3->validate(&config));
    assert(!v3->evaluate(7100000,&config,out,8));
    assert(out[0]==0. && out[1]==0.);
    return 0;
}
