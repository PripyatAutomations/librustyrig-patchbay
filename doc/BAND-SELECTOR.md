# Frequency → Band Selector (8 outputs)

Block type: `rr-core:control/band-selector-8`  
Category: Control

The patchbay routing module now exports a host-neutral multi-output
decoder (`rrpb_band_selector_entry_v1`). It accepts one numeric **FREQUENCY**
input measured in absolute **Hz** and produces eight stable output pins
(`BAND1` through `BAND8`), with exactly one output high at 10 V.

Each instance must have an operator-defined set of eight half-open ranges
(`[start_hz, stop_hz)`). No fixed ham-band plan is assumed: the mapping
belongs to the actual board/filter wiring. An unset range is `0,0`.
Ranges must not overlap. Invalid/unavailable frequency or bad configuration
deasserts every output; an unmatched valid frequency also leaves all low.
That is essential when switching physical RF relays.

Intended graph wiring:

```text
Rig VFO A (frequency Hz)
        |
        v
  Band Selector (8) ---- BAND1 ---> GPIO output (band relay #1)
       |                BAND2 ---> GPIO output (band relay #2)
       |                BAND3 ---> GPIO output (band relay #3)
       |                    ...
       +---------------- BAND8 ---> GPIO output (band relay #8)
```

The block does **not** call GPIO directly, select a board profile, or
auto-plumb server wires. An operator wires each output to the existing
server GPIO control block explicitly. RX/TX sequencing must ensure
break-before-make when the physical hardware requires it. For a GPIO
binary-encoded filter board, use a separate encoding module instead
of connecting one-hot outputs directly.

**Integration remaining:** the host graph must learn the new multi-output
ABI, expose eight stable NUMERIC output sockets, provide a persistent
per-instance range editor, and publish the VFO frequency as a graph
numeric control signal. The current server GPIO link infrastructure
accepts GPIO-to-GPIO links, not arbitrary patchbay CV sources, so that
boundary also needs an adapter before this can operate physical pins.
Until those pieces land, this is a discoverable patchbay descriptor and
tested pure evaluator, **not yet a functioning hardware routing path**.
