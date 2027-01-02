# Configurable frequency-to-band selector

Types:
- `rr-core:control/band-selector`: new dynamic 1–32-output type, v2 ABI.
- `rr-core:control/band-selector-8`: original fixed-eight-output
  compatibility descriptor and v1 ABI; do not change its persisted pins.

## Per-instance Properties specification

A block instance needs persistent properties independent of the selected rig:

| Property | Type | UI |
| --- | --- | --- |
| `band_count` | integer 1..32 | Number of bands (spin control) |
| `band.N.low_hz` | uint64 | Band N lower cutoff (inclusive) |
| `band.N.high_hz` | uint64 | Band N upper cutoff (exclusive) |
| `band.N.label` | optional text | Display label, e.g. 40m |
| `selected_band` | derived | Read-only matched band number, 0=none |

Frequency is a NUMBER input in **Hz**, not a property bound to a
particular VFO: operator wires the intended VFO's frequency output.
Provide 1–32 persistent outputs named `BAND1`..`BAND32`.
Their identities do not move when count changes; increasing count
adds outputs at the bottom. Decreasing count should warn about and
remove wires to pins outside the new range, without silently remapping
any remaining wires.

Each range must satisfy `0 < low_hz < high_hz`. Configured ranges must
not overlap. Adjacent boundaries are permitted; intervals are
`[low_hz, high_hz)`. UI should show Hz/kHz/MHz formatting and allow
precise numerical entry (integer Hz in the persisted model).
No built-in band plan is required: actual RF filter switching windows
are specific to each operator's hardware.

Valid matched frequency: exactly one pin HIGH (10 V), all others LOW.
Unmatched: all LOW. Missing/NaN/out-of-range frequency, corrupted
configuration, or an upstream unavailable input: all LOW. No latching
of the previous band after loss of input. Connected GPIO outputs must
have an explicit deasserted safe state.

The v2 pure evaluator and stable-pin-name generator, plus the v3
property discovery/validation interface, are in `rrpb.routing` with
unit coverage. The v3 API enumerates `band_count`, per-band cutoff Hz
and labels, validates the complete instance configuration before use,
and deasserts all outputs when settings are invalid. The host must
persist this model and apply edits atomically, including pin removal
warnings when reducing `band_count`. **Remaining host work:**
wire the module's new multi-output ABI into the graph runtime and the
per-block Properties UI, persist the model, and implement CV-to-GPIO
wire delivery. Merely installing the module does not make the new pins
or property sheet functional in GTK or rrserver.

## Intentional graph separation

```text
Rig VFO A: frequency (Hz)
        |
        v
Band Selector (properties: count + cutoffs)
   | BAND1        | BAND2       | BAND3    ...
   v              v             v
  GPIO relay 1   GPIO relay 2  GPIO relay 3
       \           |          /
        physical RF filter/band-switch assembly
```

The selector only chooses a control output. A downstream **physical
filter model** should be a separate graph block representing an LPF,
BPF, preselector or cascade. Its properties should eventually support
measured or estimated magnitude response vs frequency, insertion loss
(dB), cutoff frequencies, stopband attenuation, return loss and power
rating where known. Frequency-dependent curves can feed a graph
prediction/preview path, but must not silently alter the actual DSP
audio/IQ signal. Keep RF-control outputs, RF-signal modeling and
digital IQ/PCM filtering as distinct, explicitly typed connections.

Where safe switching requires it, add a sequencing/interlock block
between the selector and GPIO (deassert old path, settle, then assert
new path). Do not hide a generic switch delay in `backend.sbitx`.

The same arrangement should serve later hardware targets, including
the **Corvus Radioberry branch**. A radio backend publishes frequency
and board resources; the operator decides wiring via compound blocks,
pages and trunks, without hard-coded band-to-GPIO assumptions.
