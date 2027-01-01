# Native radio DSP integration

The ordinary PCM processor ABI is intentionally not used to transport real IF
or complex IQ. The new radio.dsp.h contract separates real IF, IQ pairs, and
mono audio, with independent input/output clocks and bounded frame capacity.
It is a provider contract only: registry discovery and class validation are implemented. A prepared processor wrapper now validates formats and owns the lease and
instance. Graph scheduling, state handoff and WDSP adapters are subsequent work. Do not expose
these classes as working blocks until the host can execute their typed pins.

For sBitx the codec's left lane is 96 kHz real IF, centered at 24 kHz; right
lane is microphone. The hardware worker must not choose modulation. The graph
can translate IF to IQ, filter, demodulate or route to spectrum/modem blocks.
WDSP is preferred for DSP algorithms where supported by its actual exported
API. No hidden sample rate conversion. Keep IQ local to the radio host unless
explicitly routed. Hardware protection and PTT authorization remain separate.

A provider lacking state transfer support must not be hot-replaced in an active
graph. Deactivation and re-preparation are required until a state contract is
implemented.

Radio modules export `rrpb_radio_dsp_entry_v1`. Class IDs identify algorithms,
not the implementation library (e.g. `rr-core:dsp/ssb-demodulator`). Each
class has stable input/output symbols, explicit format and rate ranges.
Providers are pinned by registry leases. The legacy PCM pin adapter does not
publish radio pins; hosts must explicitly query `rrpb_lease_radio_class`.

The host uses rrpb_radio_processor_create/process/reset/destroy to own each
prepared instance. Invalid frame contracts and provider failures latch a fault;
no output is published until a quiesced reset. The first output after reset
is marked discontinuous, even if the algorithm initially buffers input.
The provider must handle discontinuity notifications without allocation.
