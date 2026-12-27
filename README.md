# librustyrig-patchbay

Independently packaged RustyRig patchbay core and block families.

**Bootstrap status:** This currently provides a cross-platform GLib GModule
loader, versioned module descriptor ABI, generation-aware registry and lease
pinning, plus logic, routing and timer *descriptor* modules. Debian packages
are available for core, SDK, logic, routing, and timers. A real executable
utility-DSP provider has also been copied under blocks/dsp/ and can be built
separately after installing librustyrig-dev. It does **not** yet execute
blocks, suspend graphs, migrate instances, monitor files, or integrate with
rrclient/rrserver/rrpk. The old host implementation remains authoritative.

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
- Leases pin descriptors and code until released. The host must also drain
  active callbacks/workers before collecting superseded generations.
- ABI fingerprint is a *contract identifier*: bump it for any ABI-affecting
  change. It is intentionally not an arbitrary Git commit hash.
- Module init and shutdown must never recursively call the registry.
- On Linux, dpkg can remove the previous pathname while a mapped module
  remains loaded. Windows loaders require distinct filenames and staged upgrades.
- Production reload must suspend, quiesce and drain the graph, safely handle
  TX/PTT, validate and migrate state, then resume or roll back. This transaction
  is **not implemented** in the bootstrap loader.

## Current Debian outputs and further split

Current binary packages are `librustyrig-patchbay-{core,dev,logic,routing,timers}`.
Use Debian profiles `pkg.rrpb.<component>-only` for targeted binary builds.
DSP, audio, controls, meters, generators and transports still require proper
host-runtime integration and/or later-stage builds. The utility-DSP code is
not installed by the core package, avoiding a dependency cycle with
librustyrig-dev. The rrpk build DAG includes this repository. Generic wires and graph connection semantics remain
shared. Runtime audio processing stays in fwdsp, never GTK or rrserver.

## Additional executable DSP provider

After installing `librustyrig-dev`, run `make test-utility-dsp` to build
and exercise the extracted Beep Buster, Speech Detector, Squelch and CNG
provider. This exposes both the existing processor ABI and the new patchbay
module descriptor. It remains **inactive** in the installed client/server graph
until graph-owned suspend/drain/swap is implemented. The original
librustyrig provider stays installed in the meantime.

## Next migration steps

1. Add host graph quiescence and transactional instance handoff.
2. Add module block factory/runtime hooks with schema migrations.
3. Move existing host-neutral block implementations, preserving saved IDs.
4. Package each component independently and teach rrpk `--package`.
5. Add Config > Plugins manual reload and filesystem-watch notifications.
6. Test live local/remote graph upgrades and active-TX safety.
