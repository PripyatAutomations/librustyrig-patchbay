# librustyrig-patchbay

Independently packaged RustyRig patchbay core and block families.

**Bootstrap status:** This currently provides a cross-platform GLib GModule
loader, versioned module descriptor ABI, generation-aware discovery and lease
pinning, and a logic-block *descriptor* module. It does **not** yet execute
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

## Planned source-package split

`core`, `routing`, `audio`, `dsp`, `logic`, `controls`,
`meters`, `generators`, `transports` are intended as separate buildable
source packages under this one repository, with `-dev` SDK packaging and an
rrpk dependency graph. Generic wires and graph connection semantics remain
shared. Runtime audio processing stays in fwdsp, never GTK or rrserver.

## Next migration steps

1. Add host graph quiescence and transactional instance handoff.
2. Add module block factory/runtime hooks with schema migrations.
3. Move existing host-neutral block implementations, preserving saved IDs.
4. Package each component independently and teach rrpk `--package`.
5. Add Config > Plugins manual reload and filesystem-watch notifications.
6. Test live local/remote graph upgrades and active-TX safety.
