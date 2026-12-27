# librustyrig-patchbay

Independently packaged RustyRig patchbay core and block families.

**Bootstrap status:** This currently provides a cross-platform GLib GModule
loader, versioned module descriptor ABI, generation-aware registry and lease
pinning, plus logic, routing and timer *descriptor* modules. Executable
Squelch/CNG and Beep Buster/Speech Detector modules now compile entirely
from patchbay-owned C DSP sources and headers, without requiring librustyrig.
They expose the existing processor ABI and can process audio independently.
**They are not activated by rrclient/rrserver yet:** graph suspend/drain,
instance handoff and Config > Plugins reload integration remain unfinished.
rrpk can fetch and package this repository without recompiling librustyrig.

## Build locally

```sh
make
```

Requires a C compiler, GLib and gmodule-2.0 development files. Example:
`pkg-config --modversion gmodule-2.0`.

`GENERATION=YYYYMMDDNN` identifies an immutable module build. Production
builds must allocate NN without collision and supply a source revision;
the default `01` is for bootstrap testing, not concurrent CI releases.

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
  TX/PTT, validate and migrate state, then resume or roll back. This transaction
  is **not implemented** in the bootstrap loader.

## Current Debian outputs and further split

Current binary packages are
`librustyrig-patchbay-{core,dev,logic,routing,timers,audio,dsp,filters}`.
Use Debian profiles `pkg.rrpb.<component>-only` for targeted binary builds.
Audio and DSP packages own their processing code and do not depend on
librustyrig libraries; all seven binary packages come from this repo.
Controls, meters, generators and transports remain to be extracted. The filters module currently has executable low/band/high-pass processor classes, but the host must still activate them.
Generic wires and graph connections stay shared in the host graph engine.
GStreamer execution remains exclusively in fwdsp; basic native DSP
processing is part of these standalone block modules.

## Executable modules

Run `make test` to build and test the modules. `make test-utility-dsp`
exercises save/restore and PCM processing for both families. The modules
export `rrpb_module_query` plus the established
`rr_block_plugin_entry_v1` runtime interface. The DSP symbols inside each
module are hidden to avoid collisions with the legacy librustyrig runtime.
The host still owns the active instances until suspend/drain/swap is wired.
The legacy utility provider remains available during the migration.

## Next migration steps

1. Add host graph quiescence and transactional instance handoff.
2. Add module block factory/runtime hooks with schema migrations.
3. Continue extracting host-neutral block implementations with stable IDs.
4. Extend targeted packaging to additional block families.
5. Add Config > Plugins manual reload and filesystem-watch notifications.
6. Test live local/remote graph upgrades and active-TX safety.

## Pre-release hot reload (v1.2.1-pre)

The core provides `rrpb_registry_scan`, a GLib directory monitor
(`rrpb_watch_new`) and `rrpb_registry_handoff`. The latter is an
all-or-nothing, host-quiesced transaction across live block instances;
replacement state is prepared before any pointer is swapped. Failed
restoration discards staged instances and resumes the original generation.
The host must supply a stop/drain/resume barrier that includes PCM, property,
script and event callbacks and applies its active-TX/PTT policy. An active
transmission can defer reload instead of being forcibly interrupted.

**Still outstanding:** wiring these APIs to the existing rrclient/rrserver
utility block executor, remote administration and an in-app Reload action.
Installing a module package currently makes the new generation discoverable,
but existing inline utility instances do not switch automatically yet.
