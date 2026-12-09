# Lessons from real terminals

These are things we learned while getting ISOBUS Virtual Terminal (VT) object pools to work on real displays. Each one cost a field trip. For details on each terminal, see [TERMINALS.md](TERMINALS.md), which is generated from `terminals/terminals.json`.

## Ask the terminal what it supports, then build for it

Before the upload, the VT reports its version, data mask size, soft key size and fonts. `VtSession` calls your `PoolBuilder` at that point with a `Target`.

- **Version 3 terminals reject version 4 bits.** The Ag Leader Integra rejected a pool with "invalid object pool" because Output String objects used the vertical justification bits. Those bits are reserved in version 3. `PoolWriter` drops them for `vtVersion < 4` and centres text by position instead. `host::validate_pool` checks for this.
- **Fonts are not guaranteed.** A terminal reports the font sizes it has. `pick_font` picks the largest supported font that fits the scaled box, so text never falls back to a size the terminal lacks.
- **The pool size must not depend on the terminal.** The size is announced before the terminal's sizes are known, so every `Target` must produce the same number of bytes. Only values may change. `PoolWriter` keeps this true: it always writes the same objects, and only their coordinates and font choices change.

## Don't let AgIsoStack++ scale the pool

AgIsoStack++ can scale a pool to the terminal, but its font table maps 12x16 to 8x12 for scale factors from 0.75 to 1.30. On the InCommand Go (82 px soft keys, design 72 px, scale 1.14) the key labels became tiny. Lay the pool out for the terminal instead: `PoolWriter::use_mask_coordinates()` / `use_soft_key_coordinates()` take care of it.

## Stored pools and version labels

Terminals store pools under a version label (7 characters) and load them from memory next time. `version_label(pool, prefix)` is a prefix plus a CRC of the design pool, so any change to the pool gets a new label and is uploaded again. An unchanged pool loads in about a second.

## A VT that goes away (switched off, unplugged, swapped)

**Symptom:** the pool loads at power-up. Then the display is switched off, unplugged or swapped for another terminal, and the pool never shows again until the module is restarted.

**Cause** (AgIsoStack++ network manager):

- The VT client is paired with "the VT" through a `PartneredControlFunction`. That partner moves to another terminal only when it is *offline*.
- A control function is marked offline only after it misses **two network-wide** requests for address claim.
- Terminals do send address claim requests, but Ag Leader displays send them *to a specific address*. Those don't count.
- So a terminal that disappears is never declared offline:
  - **New terminal at another address:** the session stays bound to the old, silent one forever.
  - **New terminal at the same address (0x26):** the old one loses the address, but the partner only takes the new NAME on a *later* claim, which never comes unless someone asks.

**First fix (not enough on real displays):** roll-call the network while no VT is connected, with network-wide requests for address claim. The silent terminal misses two of them and goes offline, and the partner moves to the one that answers. This worked on the simulated bus, but on the Integra and InCommand Go the module still had to be restarted.

**Fix that doesn't depend on the network manager's offline logic:** do what a restart does.

- `VtSession` listens to every VT's VT Status message (once a second, global) and keeps a list of VTs by NAME.
- If the VT in use has stopped sending status, no connection for 8 s, and another VT is sending it, the session:
  1. terminates the VT client;
  2. deactivates the partner (the network manager keeps its VT as an external control function);
  3. creates a new partner filtered on the new VT's NAME (identity number, manufacturer, ECU and function instance), which is matched at once to the known VT;
  4. starts a fresh VT client.
- The roll-call is kept, because the network manager drops global messages from a source it has no claim for. A VT is only seen once it has claimed.
- The same rebind handles a "NEXT VT" key (`next_vt()`) and `restart()`. The firmware stores `vt_name()` after each connection and passes it back as `SessionOptions::preferredVt`, so the VT used last is chosen at power-up (waiting up to 20 s for it).

`test/vt_swap_test.cpp` reproduces the swap on a virtual CAN bus and checks each step of the rebind.

## The CAN bus itself

- **Don't NACK address claim requests.** The Ag Leader terminals request our address claim directly (destination-specific). AgIsoStack++ sends the claim but also a NACK (PGN 59392), because nobody registered the request. The terminal logs warnings and may ignore the module. `esp::answer_address_claim_requests()` registers a handler that claims the request without a NACK.
- **Bus-off is not recovered by the TWAI plugin.** After a wiring fault the controller stays bus-off and the node goes silent for good. `esp::TwaiSupervisor::tick()` starts recovery and restarts the driver.
- **Check termination first.** Measure across CAN-H and CAN-L with power off: 60 Ω means two 120 Ω terminators, which is correct. A flood of `ESP_ERR_TIMEOUT` on transmit means nobody is acknowledging: wrong pins, wrong bus (an ISOBUS display is often on "CAN B"), or no termination.
- **Log flooding.** A CAN error can repeat 35 times a second. `esp::install_log_sink()` collapses repeats.

## Reading a rejection

When a terminal rejects a pool, AgIsoStack++ logs the error codes and the faulty object. `RejectionCapture` keeps the last report, and `VtSession::print_diagnostics(namer)` prints it with your object names. Always check the reported object first: it is usually the object right after the one that is actually wrong.
