# Slew Limiter — shared native CV provider

Status: native provider, shared scheduled graph adapter, Local/Remote
placement and properties, script bindings and graph save/restore are
implemented on the source repositories' `v1.2.1-pre` branches.
**Builds, runtime tests and real-radio verification have not run.**
Local uses the existing client control graph; Remote uses rrserver's
revisioned routing document and 25 ms server control scheduler.
Hardware PTT policy remains separate and cannot be inferred from CV.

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

## Local use

In Local Routing, Add → Controls → Slew Limiter (CV), click to place,
wire a scalar control source to CV IN and consumers to CV OUT.
Properties exposes Rise time and Fall time, in milliseconds.
RustyScript can create a block with `routing.logic.create("SLEW")`
and update its timing via `routing.logic.slew(id,rise_ms,fall_ms)`.
The graph persists block position, timing and wire identities.
No active ramp state is restored after restart.

## Remote use

In Remote Routing, Add → Controls → CV Source (script-controlled) and
Slew Limiter (CV), then wire CV Source OUT to Slew CV IN. Apply the
revisioned document to the selected rrserver. Set a source with
`routing.server.selector.cv("cv.source.1",0,10)`; the server advances
the slew every 25 ms, even with a steady target. Its output can be
assigned as the CV source of a trunk selector.
Update active rise/fall timing via
`routing.server.slew.set("slew.1",1000,1500)`, or use the block's
Properties dialog and Apply to save the graph.
The server rejects forged script writes to a managed Slew output.

Both patchbays share exactly the same native slew operator and
safe handling of missing/invalid input; neither implementation is a
second JavaScript or GTK algorithm.

## Verification and limitations

The native module and shared adapter have added tests for ramp direction,
speed, invalid source, clock regression, property validation, graph restore
and rollback, but the suite has **not been executed**. Client/server
integration and installation still need a rebuild and tester validation.
The UI exposes the principal rise/fall controls; the provider's additional
`minimum`, `maximum` and `safe_value` capabilities remain available in
the C ABI but are not yet wired into both property dialogs.
This block is not a hardware TX interlock, and may not be treated as a
substitute for backend PTT watchdogs.
