# TX Sequencer / Interlock (native module)

**Status:** the shared, host-neutral `control:tx-sequencer` state-machine
provider is implemented and packaged in `librustyrig-patchbay-routing`.
**Not yet a placeable/executable block** in either Local or Remote patchbay:
both host control schedulers, typed socket registration, configuration dialogs,
script property forwarding, persistence, and server PTT authorization still
need to be connected. Do not advertise this as working hardware protection.

## Signals

Inputs (validated control values, never inferred from a disconnected wire):

- **REQUEST** — upstream PTT request. A high REQUEST at startup requires
  manual fault acknowledgment; restoring a graph never keys the radio.
- **PERMIT** — policy/permission/interlock validation, controlled by the
  server for hardware TX; invalid/missing permission fails closed.
- **READY** — feedback that the external antenna/PA preparation has finished.
- **RF OFF** — confirmed actual transmitter dekeyed (not merely commanded).
- **RESET FAULT** — acknowledgement accepted only after RF OFF is verified and
  REQUEST is low.

Outputs (recommended stable labels):

- **PREPARE** — operate preparation relays/enable lines.
- **KEY REQUEST** — request TX from the server arbiter, not a raw PTT GPIO.
- **TX READY** — key request active.
- **FAULT**, with fault reason as an observable property.

All outputs must be invalidated if a provider is missing. On FAULT, KEY
REQUEST is always false; PREPARE remains held while RF OFF is unconfirmed.

## State machine

`IDLE → PREPARE → KEYED → RELEASE → IDLE`, or `FAULT`.

- PREPARE sets PREPARE high; KEY REQUEST waits for **both** validated READY
  and the configured `prekey_delay_ms`. READY timeout latches FAULT.
- KEYED immediately drops KEY REQUEST if REQUEST falls, PERMIT/READY becomes
  invalid/false, or `max_tx_ms` expires; no key-off delay is permitted.
- RELEASE ignores new REQUEST edges and holds PREPARE until both hardware
  RF OFF feedback and `release_delay_ms` are satisfied.
- Missing RF OFF feedback times out and latches FAULT; PREPARE is held until
  RF OFF is confirmed. Fault reset is explicit, not a side effect of reconnect.
- Monotonic clock regression faults immediately.

Defaults are illustrative only and **must be approved for the attached
radio/PA hardware**: prekey 50 ms, release 100 ms, preparation timeout
2000 ms, release timeout 2000 ms, max TX 180000 ms. The properties
`prekey_delay_ms`, `release_delay_ms`, `prepare_timeout_ms`,
`release_timeout_ms`, and `max_tx_ms` have a shared validated setter
for both graphical properties and RustyScript. Changes are atomic.

## Non-negotiable hardware isolation

The sequencer's timer **cannot itself guarantee forced dekey if the process
hangs, the scheduler stalls, the network fails, or a script is unloaded**.
rrserver must enforce an *independent* PTT watchdog in the final backend
arbiter (ideally a hardware-safe watchdog at the device) and refuse any
graph/script path that writes the backend key line directly. Backend RF OFF
feedback must be positive and authoritative. Never connect PREPARE or
KEY REQUEST to a raw PTT output without the server interlock.

Hot module replacement may retain instance config, but never restore an
active KEY REQUEST. New generation activation must return to a safe state
unless a server-controlled quiescence policy explicitly establishes the
current permit and RF OFF status.

## Required integration before release

1. Bind exactly the same block schema for Local and Remote, including named
   typed pins and persistent IDs, wires, and five timing properties.
2. Run the module on a monotonic host control timer, independent of GTK paint
   loops or PCM callbacks. Publish live phase, output and fault status.
3. Provide common Properties UI and RustyScript access to timing/limits.
4. Integrate KEY REQUEST with rrserver's PTT arbiter and hard watchdog.
5. Validate actual relay settle and RF OFF feedback on simulated hardware
   before enabling any RF transmit path. Fault and disconnect behavior must
   be safe even when graph execution fails.
6. Run module and host integration tests; never permit raw graph wiring to
   override the final TX safety authority.
