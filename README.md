# librustyrig-patchbay

Independently packaged RustyRig patchbay core and block families.

**Bootstrap status:** This currently provides a cross-platform GLib GModule
loader, versioned module descriptor ABI, generation-aware registry and lease
pinning, plus logic, routing and timer *descriptor* modules. Executable
Squelch/CNG and Beep Buster/Speech Detector modules now compile entirely
from patchbay-owned C DSP sources and headers, without requiring librustyrig.
They expose the existing processor ABI and can process audio independently.
**Client integration is in progress:** rrclient now creates Squelch, CNG and
Speech Detector through external module instances, with a bounded callback
gate for live generation replacement. The server, Beep Buster telemetry,
remaining block families, and complete graph-owned TX-safe handoff are not
yet migrated.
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
- Executable instances expose `rrpb_instance_replace_live()`: it gates
  wrapper-owned PCM/property callbacks, drains them off the audio thread,
  migrates state and resumes or rolls back. Graph-owned TX/PTT coordination,
  scripts and any host callbacks outside this wrapper remain host obligations.

## Current Debian outputs and further split

Current binary packages are
`librustyrig-patchbay-{core,dev,logic,routing,timers,audio,dsp}`.
Use Debian profiles `pkg.rrpb.<component>-only` for targeted binary builds.
Audio and DSP packages own their processing code and do not depend on
librustyrig libraries; all seven binary packages come from this repo.
Controls, meters, generators and transports remain to be extracted.
Generic wires and graph connections stay shared in the host graph engine.
GStreamer execution remains exclusively in fwdsp; basic native DSP
processing is part of these standalone block modules.

## Executable modules

Run `make test` to build and test the modules. `make test-utility-dsp`
exercises save/restore and PCM processing for both families. The modules
export `rrpb_module_query` plus the established
`rr_block_plugin_entry_v1` runtime interface. The DSP symbols inside each
module are hidden to avoid collisions with the legacy librustyrig runtime.
The client now uses module-owned instances for Squelch, CNG and Speech
Detector by default. Other utility kinds stay unavailable until migrated;
the temporary `RR_PATCHBAY_ALLOW_LEGACY_UTILITIES=1` recovery override is
still available. Server integration remains incomplete.

## Next migration steps

1. Complete graph-owned TX/PTT quiescence and safe deferral for connected TX.
2. Migrate Beep Buster's full notch telemetry and remaining utility kinds.
3. Continue extracting controls, indicators, generators and transports.
4. Connect server-owned graph nodes to the same module runtime.
5. Add a complete Config > Plugins UI and authenticated server reload actions.
6. Validate GTK and server builds, live Local/Remote upgrades and TX safety.
