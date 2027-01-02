# librustyrig-patchbay

Independently packaged RustyRig patchbay core and block families.

**Bootstrap status:** This currently provides a cross-platform GLib GModule
loader, versioned module descriptor ABI, generation-aware registry and lease
pinning, plus logic and routing control operators and a timer transition runtime. Executable
Squelch/CNG and Beep Buster/Speech Detector modules now compile entirely
from patchbay-owned C DSP sources and headers, without requiring librustyrig.
They expose the existing processor ABI and can process audio independently.
On SDK-enabled client builds, logic gates, Speech Detector, Beep Buster,
Tone Detector, Squelch, CNG, Noise Gate, Limiter/Clipper, native
low/band/high-pass filters and 1->8/8->1 PCM switch selection execute through
leased module generations rather than legacy DSP/control callbacks.
Beep Buster operates natively at 16/44.1/48 kHz with six notch-track
telemetry rows. Its native state uses v4 and migrates v1/v2/v3 snapshots;
the client can activate modules added after graph creation. Missing
providers fail closed (audio blocks silence their output; detectors mark
the control state invalid), and logic/DSP reloads defer while TX is active.
Other graph blocks still use their existing execution paths until host-owned
state, control pins and safe reload semantics are migrated.
rrpk can fetch and package this repository without recompiling librustyrig.

## Build locally

```sh
make
```

Requires a C compiler, GLib and gmodule-2.0 development files. Example:
`pkg-config --modversion gmodule-2.0`.

`GENERATION=YYYYMMDDNNNNNN` identifies an immutable module build. Debian
packaging uses the UTC date and a six-digit rrpk build revision (1–999999).
The loader compares uint64_t generations numerically; the expanded format
supersedes existing ten-digit generations without changing the module ABI.
Production builds must allocate revisions without collision and supply a
source revision; the default `000001` is for bootstrap testing, not
concurrent CI releases.

## Contract

- Stable block type IDs are serialized into graphs.
- A module exports `rrpb_module_query` with a descriptor containing the ABI
  version, ABI fingerprint, stable module ID and build generation.
- New module generations are loaded from unique immutable filenames. Never
  overwrite a live library in place.
- Leases pin descriptors, executable processor callbacks and code until
  released. Runtime class IDs are validated against catalog IDs on load.
- `rrpb_registry_scan()` discovers versioned modules in one administrator-
  trusted directory without activating or rewiring running graph instances.
- The host must drain active callbacks/workers before collecting superseded
  generations; both catalog and processor unload guards are honored.
- ABI fingerprint is a *contract identifier*: bump it for any ABI-affecting
  change. It is intentionally not an arbitrary Git commit hash.
- Module init and shutdown must never recursively call the registry.
- On Linux, dpkg can remove the previous pathname while a mapped module
  remains loaded. Windows loaders require distinct filenames and staged upgrades.
- Production reload must suspend, quiesce and drain the graph, safely handle
  TX/PTT, validate and migrate state, then resume or roll back. The reusable core now provides this transaction, but every host must still
  implement its own correct callback/PTT barrier.

## Headless module pin inventory (v1.2.1-pre)

An acquired `rrpb_lease` can enumerate real, loaded DSP and multiport
socket declarations using `rrpb_lease_pins(lease, out, capacity)`. The
caller supplies storage; the function returns the total count even if the
buffer is too small. Returned socket ID strings are borrowed from the
generation, so retain the lease while inspecting them. This API uses no GTK
or curses and is suitable for local/server/TUI adapters.

For v1 processor/multiport classes, PCM_F32, NUMBER and BOOLEAN map to
concrete RustyScript pin masks (bits 3, 2 and 1 respectively). No module
is advertised as `ANY` merely because its block type is a switch or gate.
The v1 ABI does **not** declare semantic PTT/COS authorization, so the
generic role is returned, deliberately; consumers must not guess roles
from string IDs like `output.cos`. Additional multi-type capability
metadata needs an explicit versioned provider declaration rather than a
change to these existing ABI v1 layouts. The host remains responsible
for stable numeric socket identity, the actual graph and PTT permission.

The directory scan test exercises this inventory with a live Beep Buster
module and a multiport switch, including capacity truncation and the
lack of invented pin contracts on descriptor-only logic modules.

The inventory also provides `socket_id`, deterministically derived from
the immutable provider pin symbol via `rrpb_pin_socket_id()`. This is a
module-local 32-bit FNV-1a identifier. Duplicate IDs, invalid/overlong
symbols, and hash collisions within a class reject that module generation
on load; **never** resolve conflicts by renumbering pins according to their
array order. Layout changes and translated captions cannot move cables.

Where both SDKs are available, an optional headless adapter
`<rrpb/rustyrig.graph.adapter.h>` exposes
`rrpb_register_lease_graph_pins(graph, instance, lease, pcm_rate_hz)`.
It registers a complete v1 module's concrete PCM/CV/Boolean pins as one
graph transaction, rolling back every socket on a rejected declaration.
The adapter is deliberately **not** in `rrpb-core` and has no GTK or TUI
dependency. It does not activate an executor, rewire live graphs, reload
workers, or authorize TX/PTT; those remain host-controlled.

### Graph-aware live instance lifecycle (optional two-SDK host adapter)

The same `<rrpb/rustyrig.graph.adapter.h>` supplies two headless
lifecycle operations for single-PCM processor modules:

- `rrpb_graph_live_block_create()` stages the executable instance
  **before** publishing the module's complete stable socket inventory.
  Creation or registration failure destroys the staged instance and
  leaves the graph unmodified. The graph node must already exist, and
  the caller owns the control-thread graph lock/quiescence.
- `rrpb_graph_live_blocks_handoff()` checks that *every* supplied live
  block and its newest candidate have exactly the same graph socket
  contracts (type, direction, clock, role, stable socket ID), then invokes
  the existing `rrpb_registry_handoff()` transaction. That core
  transaction owns PTT-aware suspension, DSP state save/restore, rollback,
  and lease swapping. Call with the complete module instance set for
  the affected graph; never attempt partial-generation handoffs.

The adapter does **not** install itself into the existing client utility
registry automatically, nor does it create graph wires or a remote server
executor. Hosts must explicitly adopt it during instance creation and
module reload, under their already-established graph/PTT barriers. A
schema-changing module version is rejected on live replacement rather than
silently abandoning wired pins; offline schema migration remains future
work. Current adapter coverage is single-PCM processor instances; multiport,
generator, control, and timer handoffs retain their existing specialized
paths.

An opt-in integration target `make test-graph-adapter` requires an
installed `librustyrig` SDK and loads an actual DSP module. It is
excluded from the standalone `make test` target to keep the patchbay
core buildable without RustyRig. Neither this target nor the default tests
have been run as part of the source changes.

## Current Debian outputs and further split

Current binary packages are
`librustyrig-patchbay-{core,dev,logic,routing,timers,meters,generators,audio,dsp,filters,detectors,switches}`.
Use Debian profiles `pkg.rrpb.<component>-only` for targeted binary builds.
Audio and DSP packages own their processing code and do not depend on
librustyrig libraries; all ten binary packages come from this repo.
Control widgets, host meter display state, recorder I/O and physical/network transports remain host-owned. Native PCM generator processing and voltage/PCM meter measurement are now standalone.
The client activates low/band/high-pass filters through the installed filters
module; older built-in code remains for SDKless builds until platform
packaging and runtime parity are complete.
Generic wires and graph connections stay shared in the host graph engine.
GStreamer execution remains exclusively in fwdsp; basic native DSP
processing is part of these standalone block modules.

## Migration boundary (v1.2.1-pre)

The client is modular for the native signal processors listed above, **when
built against the patchbay SDK**. Legacy processing remains compiled on
SDK-less platforms while module DLL/dylib installation is not implemented.
The old C structs may also remain for profile migration or diagnostics;
their presence does not mean the native processor path is used.

Not yet extracted into executable modules:
- Client control widgets, meter presentation, recorder and transport adapters,
  recorder and transport adapters. Tone Detector PCM/spectral state is in
  `rrpb.detectors`; 1->8 and 8->1 PCM selection is in `rrpb.switches`.
  Their host still owns CV, source clock conversion, graph wires and
  COS/active-socket publication.
- Server-owned tone detector and CW edge tracking, server graph execution
  bindings, physical/virtual radio backends and transport endpoints.
- Cross-platform Windows/macOS module packaging and full loader parity.

Module generation swaps must still respect server and client PTT interlocks.
No module receives TX authorization by virtue of producing PCM or CV.
Graph ownership, wiring, stable IDs and Local/Remote editor state are host
responsibilities; GStreamer stays in fwdsp.

## Native PCM engine provider

`rrpb-engine` is an independently loaded DSO in the audio package. It owns
clocked mixing, producer FIR conversion, standalone streaming resamplers,
channel fan-in, and the native I/Q oscillator. The validated engine v1 API
pins one generation across all related handles and worker callbacks.
The public audio-engine compatibility entry points delegate to a single
process-pinned generation selected by rrpb_engine_default(). Missing
modules return unavailable, with no in-process fallback. Callers must not
pass a handle across generations. Full live worker-state
handoff is not implemented by this ABI yet. Do not unload a generation
while any engine, converter, or callback remains live. The default
compatibility table is process-pinned, including its missing-provider
result; installing a replacement engine currently requires a restart.

## Executable modules

Run `make test` to build and test the modules. `make test-utility-dsp`
exercises save/restore and PCM processing for both families. The modules
export `rrpb_module_query` plus the established
`rr_block_plugin_entry_v1` runtime interface. The DSP symbols inside each
module are hidden to avoid collisions with the legacy librustyrig runtime.
Host-owned graph wiring and identity remain distinct from the module-owned
runtime state. The client leases these native PCM runtime families when built with the
patchbay SDK. Missing providers are reported and fail closed; SDKless
platforms still retain historical host executors until packaging parity.
The logic control provider implements 2–32-input Boolean reductions
(including XOR/XNOR parity) to match existing saved control graphs. The
client's published control graph now calls the generation-leased logic module
when its installed SDK and executable provider are available; scalar and
sampled CV paths use the same module evaluator, and missing/invalid wires
still fail closed. Its lease is intentionally retained for the process lifetime,
not hot-swapped while any graph callback can reference it.

**Migration remaining:** SDKless platforms still use legacy evaluation.
Remote/server graph execution, controls/indicators and calendar scheduling,
transports and additional DSP families still require module-backed integration.
The client now supports a quiesced logic-module handoff and retires unleased
generations; this does not yet constitute full client/server block modularity.

## Next migration steps

1. Add host graph quiescence and transactional instance handoff.
2. Add module block factory/runtime hooks with schema migrations.
3. Continue extracting host-neutral block implementations with stable IDs.
4. Extend targeted packaging to additional block families.
5. Add Config > Plugins manual reload and filesystem-watch notifications.
6. Test live local/remote graph upgrades and active-TX safety.


## Reusing blocks in other applications

The standalone C SDK does not require RustyRig client/server, GTK, GStreamer
or a radio connection. Use `pkg-config --cflags --libs librustyrig-patchbay`
and include `rrpb/loader.h` and `rrpb/control.h`. See
[`examples/control-cli.c`](examples/control-cli.c) for a minimal client.

`rrpb_control_entry_v1` supplies stable class IDs and port names for
voltage-based operators. The logic family implements AND, OR, XOR, NOT,
NAND, NOR, XNOR, TRUE and FALSE; the routing family implements A/B
selection. Boolean gates return 0 or 10 V. **NOT is an analog inverter**
(`10.0 - clamp(input, 0, 10)`), so 5 V stays 5 V.

The reusable core loader validates ABI, class IDs, and port symbols.
`rrpb_registry_catalog()` returns **copied**, latest-generation metadata
and PCM/control capability flags, so a GUI, TUI or headless management
program can build the same block picker without holding pointers into a
loaded module. The host remains free to draw its own UI. A
caller must **hold a lease** while invoking an operator. New generations
can be swapped through `rrpb_control_handoff()` after its host-owned
quiescence/PTT barrier succeeds. This preserves graph pins and wires and
does not require GTK or application restart. Applications without a
graph/editor can use the operators directly.

**Host integration is a separate task:** RustyRig's existing RustyScript
control graph currently remains authoritative for routing and logic execution
while we validate this new backend. Do not silently replace its variable-
input gates or switch pin semantics until their complete interfaces match.

## Pre-release hot reload (v1.2.1-pre)

The core provides `rrpb_registry_scan`, a GLib directory monitor
(`rrpb_watch_new`) and `rrpb_registry_handoff`. The latter is an
all-or-nothing, host-quiesced transaction across live block instances;
replacement state is prepared before any pointer is swapped. Failed
restoration discards staged instances and resumes the original generation.
The host must supply a stop/drain/resume barrier that includes PCM, property,
script and event callbacks and applies its active-TX/PTT policy. An active
transmission can defer reload instead of being forcibly interrupted.

**Host integration (v1.2.1-pre):** The client has an opt-in (when the SDK
is installed) module-owned Speech Detector instance, wired to the native DSP
provider. A directory watcher and Routing Settings > Reload Native Modules
(This Client) can replace compatible VAD generations without restarting the
client. Failing to find the provider retains the existing inline VAD path.
The first client build against the new SDK has not yet been confirmed.

**Still outstanding:** migrate Beep Buster's complete telemetry and BYPASS
behavior, Squelch/CNG external control/COS semantics, filters' live CV update
behavior, timer/logic/switch runtime, server-owned modules and authenticated
Remote Reload. The graph file, block IDs and wires remain host-owned; do not
switch unsupported legacy types merely because a module was discovered.

## Timer runtime (prerelease)

The `rrpb.timers` shared library now exports `rrpb_timer_entry_v1` with
`reset`, `arm`, and `tick`. Callers retrieve it through `rrpb_lease_timer`
while holding a generation lease. It supports the five existing timer catalog
IDs; repeating deadlines coalesce late callbacks and reject overflow.
The host supplies monotonic milliseconds to duration/delay/repeat timers and
wall-clock deadlines to daily/solar timers. The host remains responsible for
calendar calculations, script events, scheduling, and preserving state during
module handoff. **The client uses module transitions for monotonic duration, delay and repeat timers; daily and solar policy remains host-calculated. Server scheduler integration is pending.**
`make test` includes the standalone timer runtime/registry regression.

## Native meter module (prerelease)

`rrpb.meters` provides stateless CV, float PCM and zero-copy interleaved signed
16-bit PCM measurement with explicit invalid/disconnected results. A leased
`rrpb_meter_api_v1` computes peak and RMS; GTK still owns seven-segment and LED
presentation. The client's local PCM voltmeter feed now uses this provider when
installed, retaining its existing host-side peak/decay compatibility behavior
when unavailable. The meter module does not own graph subscriptions or PTT.
Server meter integration, all indicator/control families, recorder and transport
ownership remain separate work; do not mistake descriptor presence for runtime
integration.

## Native generators and hot handoff

The separately packaged GPL-2.0-only `rrpb.generators` provider runs all six
existing software PCM sources (sine, two-tone, sweep, white/pink noise,
silence). It retains the existing 16/44.1/48 kHz and mono/stereo semantics,
with per-instance phase/noise history saved through the versioned generator
API. `rrpb_generator_handoff` stages a newer immutable generation behind
a host-provided quiescence/PTT barrier, restores state, then atomically swaps
live leases; failure rolls back without breaking graph cables. Client utility
generator blocks use this path when built with the patchbay SDK; SDK-less
builds retain the earlier built-in implementation. A missing native provider
produces digital silence without deleting saved wiring.

The SDK also provides `rrpb_timer_handoff` and `rrpb_meter_handoff` for
headless client, TUI and server hosts. These leave graph IDs, rendered widgets,
control source snapshots and clock subscriptions with the host. The GTK UI is
not a module dependency. No client/server restart is needed to adopt a new
compatible generation once the owning graph implements the callback barrier.
Server execution and all-OS packaging parity are still to be validated.

### Signal-independent switch interface

The optional `rrpb_switch_entry_v1` interface is available on all four
existing switch classes. It derives one data contract from connected
upstream pins; all numbered data outputs inherit the same signal ID,
format, clock and channel count. An empty input set is untyped; conflicting
input contracts fail without selecting a type from a downstream consumer.
SELECT is not a data input. The original persisted class IDs and PCM ABI
are retained; PCM A/B still has its continuous crossfade.

`rrpb_switch_forward()` forwards the original borrowed packet via a
lease-pinned selection plan. Unselected and Off ports emit nothing.
The graph host owns socket registration, topology persistence, scheduling,
selector state, downstream compatibility and TX/PTT authorization. This
SDK interface alone does not enable non-PCM ports in existing hosts:
those graph adapters must be migrated before presenting them as supported.

### Native A/B switches (generation-managed)

The `rrpb.switches` module now owns the previously inline A/B In and
A/B Out Schmitt selector, 5 ms sample-clock-aware crossfade and persisted
fade state at 16, 44.1 and 48 kHz. Both use the existing PCM multiport
entrypoint with class-specific normalized SELECT encoding (0..1000),
not the 8-way switch's ordinal selector. The client retains graph IDs,
control wires and fanout, but runs no builtin A/B processor. Both classes
are handed off with the same TX-inhibited, quiesced generation barrier as
the 8-way switches. Missing or incompatible modules produce silent/invalid
PCM rather than starting a builtin processor. The native runtime is
headless and shared by GTK and the TUI.
