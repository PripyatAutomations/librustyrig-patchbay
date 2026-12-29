# Slew Limiter — shared native CV provider

Status: native module and generation-pinned ABI implemented. The Local and
Remote **graph host adapters and placement UI are not yet connected**. This
module must not be advertised as a working graph node until those are done.

Type ID: `control:slew` (category Controls, label Slew Limiter).
Stable typed CV pins: `IN` → `OUT`, numerical 0–10 V.

A host calls `rrpb_lease_slew()` on a leased module, creates a distinct
`rrpb_slew_state_v1` for each graph instance and initializes its
`rrpb_slew_config_v1` via `api->defaults`. The host must evaluate in its
control-domain scheduler using **monotonic milliseconds**, with no GTK,
audio thread, or network call inside the callback.

Properties, identically named for scripts and property dialogs:
- `rise_ms`: milliseconds to rise across the whole configured CV range.
- `fall_ms`: milliseconds to fall across the whole configured CV range.
- `minimum`, `maximum`: clamp range, default 0 and 10 V.
- `safe_value`: startup/reset value, default 0 V.

Default rise/fall time is 500 ms. Settings changes are atomic through
`api->property_set(&config, key, value)`; invalid values are refused.
A 0 ms rise/fall means *immediate* on that edge. Scheduling delays are
bounded to 100 ms of progress per tick, including after suspension, to avoid
a sudden jump after a long pause. Invalid/disconnected input invalidates
the output and resets history; it must not be interpreted as a valid 0 V.
The first valid evaluation begins from the configured safe value.

State and settings belong to the host graph, not the plugin or UI. Keep
them across hot module generation swaps under a quiescence barrier using
`rrpb_slew_handoff`. Never persist an asserted hardware permission or
in-flight scheduler state.

## Remaining host integration (required for a usable block)

Both Local and Remote must use the **same** module and schema:

1. Register a real `control:slew` typed graph node with one CV input and
   one CV output; persist block ID, position, wires and the five properties.
2. Schedule each instance from the host's control execution loop, including
   while input holds steady and output is still approaching target.
3. Use one property descriptor for both GTK editors and scripts; expose
   `rise_ms`/`fall_ms` via existing properties and scripting mutation APIs.
4. Publish live `IN`, `OUT`, `BUSY`/ramping telemetry (BUSY may be metadata
   rather than an extra pin) to Local and Remote graph snapshots.
5. On delete/unload/disconnect: mark output invalid, stop scheduling and
   release the lease. Preserve saved configuration, not active state, on
   restart. No default auto-wiring or bypass on missing module.
6. Add graph integration tests for Local and Remote, rate changes, hot
   replacement, null/invalid CV, and changes made via properties/scripts.
   The slew limiter does **not** authorize PTT or replace a hardware
   interlock.

Until all six are delivered, there is no placeable Slew Limiter in the
Local/Remote Add menu. Do not silently implement a legacy local fallback.
