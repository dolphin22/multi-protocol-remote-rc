# CLAUDE.md

> Project context file for Claude. Read this before making any changes.

## Project

**Name:** `multi-surface-tx` — minimal multi-protocol surface RC remote prototype
**Type:** Embedded firmware + scavenged/printed hardware prototype
**One-sentence thesis:** A pistol-grip controller that speaks the MULTI serial protocol to a 4-in-1 RF module, so wheel + trigger + 2 buttons can bind and drive both a Dumbo receiver and a Radiolink receiver, with RX voltage on a tiny screen.

## The unlock

We are **not** building RF. The **DIY-Multiprotocol-TX-Module** firmware
(`pascallanger/DIY-Multiprotocol-TX-Module`) already supports Dumbo and Radiolink
(plus hundreds more). Binding, FHSS, and telemetry are already reverse-engineered.

This project is a **surface-form-factor controller + serial bridge** to that module.
The serial protocol between the MCU and the MULTI-module is the same one
OpenTX/EdgeTX uses — see `docs/` in the MULTI repo for reference.

If only Dumbo works, we have built a DDF-350 clone. **Both protocols working is
the reason this project exists.**

## Prototype scope — hardware

| Layer | Minimal choice |
|---|---|
| Control input | 1× steering pot + 1× throttle pot (scavenged from a dead pistol radio) |
| MCU | ESP32C3 dev board |
| Display | 0.96" 128×64 I2C OLED (mono, ~$2) |
| Inputs | 1× rotary encoder + 2 tactile buttons (bind, back) |
| RF | 1× 4-in-1 MULTI-module, connected over UART |
| Power | 2S LiPo + 5V/3.3V regulator (USB power OK for bench) |
| Mechanism | Reuse wheel + trigger from a dead surface radio, or 3D print + pots |

**BOM:** ~$60–80 with a bought MULTI-module, ~$40–55 if DIY'd.

**Mechanics rule:** scavenge first, print later. Do not let mechanics block firmware.
Take the fast path (gut a dead pistol radio) for the prototype.

## Prototype scope — firmware (5 things only)

1. **Read wheel + trigger** (ADC), map to CH1 + CH2, apply trim.
2. **Read 2–3 buttons** — bind, protocol-select, back.
3. **Send channel data to MULTI-module over serial** using the documented MULTI
   serial protocol (same as OpenTX/EdgeTX).
4. **Select protocol per model** — Dumbo or Radiolink, sent as a command to the
   MULTI-module. This is the whole point.
5. **Receive telemetry from MULTI-module over serial** — parse RSSI and RX
   voltage, show on OLED.

## Prototype scope — UI (one screen, one menu)

- **Home screen:** protocol name, model name, TX battery, RX voltage, RSSI, trim bars.
- **Menu:** 3 model slots (Dumbo / Radiolink / spare), bind per slot, trim reset.

No curves. No mixes. No wizard. No colour LCD.

## Must-cut list (be ruthless — this is the discipline)

Do **not** build these in the prototype:

| Feature | Why cut | Reconsider when |
|---|---|---|
| 10 channels | 4 proves the thesis (steer, throttle, aux1, aux2) | After both protocols drive |
| 10 models | 3 slots proves model memory | After protocol switching is stable |
| Colour LCD | Mono OLED is $2 and readable | After the prototype drives |
| Steering/throttle curves | Linear is fine on the bench | After a real car feels off |
| 4WS / tank / winch / cruise | Car-specific polish | After core works |
| Programmable mixes | Same | Same |
| Gyro control from TX | Receivers can be set via their own button | After both bind reliably |
| Per-channel failsafe UI | Use MULTI-module failsafe; set throttle failsafe at bind | After you've lost a car |
| PPM in/out, trainer, head tracking | Not needed to prove anything | Never for this prototype |
| USB-C DFU, updateable stack | Use whatever the MCU board has | After the prototype drives |
| Bind/protocol wizard | A 3-item menu is enough | After a second person tries it |
| Servo monitor | OLED trim bars are enough | After mixes exist |
| Idle alarm, auto power-off | Bench prototype | After it's handheld |
| Low-TX-battery alarm | Show voltage; that's enough | Same |

## Must-keep list (and why)

| Keep | Justification |
|---|---|
| Both protocols working | The only reason the project exists. |
| Model switch between protocols | Proves the multi-protocol thesis at user level, not just RF level. |
| Bind from the remote | Without it, it's a bench toy. Must bind Dumbo and Radiolink without a PC. |
| RX voltage + RSSI telemetry | Proves the telemetry normaliser works across two protocols. |
| Throttle failsafe | Safety. Non-negotiable even for a prototype. |
| TX battery voltage | Cheap, prevents killing a LiPo during testing. |
| Trim on steering + throttle | Without trim, a real car is undriveable. |
| Wheel + trigger | Must feel like a surface remote, not a stick radio. |

## Architecture hints for Claude

- **Layering:** `hal/` (MCU, ADC, OLED, UART) → `multi/` (MULTI serial protocol
  driver: send channels, bind, select protocol, parse telemetry) → `model/`
  (3 model slots, trim, protocol choice) → `ui/` (home screen + 3-item menu) → `app/`.
- **MULTI serial driver is the core abstraction.** Wrap it behind a small API:
  `multi_send_channels()`, `multi_bind()`, `multi_set_protocol(proto)`,
  `multi_read_telemetry()`. Everything else talks to that API, never to UART directly.
- **Telemetry struct** — one normalised struct populated from MULTI serial frames:
  `telemetry_t { rssi, rx_voltage, tx_voltage, valid }`.
- **Model slot** — small versioned struct: `{ name, protocol, trim[2], bind_state }`.
  Do not share protocol/bind fields across slots.
- **Channel map** — fixed for the prototype: CH1 = steering, CH2 = throttle,
  CH3 = aux1, CH4 = aux2. Do not build remapping yet.
- **UI state machine** — two states only: `HOME` and `MENU`. Menu has 3 slots +
  bind action + trim reset. Keep it dumb.

## Constraints

- Do **not** build a Dumbo-only remote with Radiolink bolted on.
- Do **not** share protocol/bind settings between model slots.
- Do **not** add features from the must-cut list without explicit instruction.
- Do **not** let mechanics block firmware progress.
- Do **not** hide RX voltage or RSSI behind a menu — they live on the home screen.

## Success criteria — prototype is done when

A user can:

1. **Bind a Dumbo receiver** using only the remote (no PC, no second radio).
2. **Drive a Dumbo car** with wheel + trigger, trims adjusted from the UI.
3. **Switch to the Radiolink slot**, bind a Radiolink receiver, and drive it.
4. **See RX voltage and RSSI** on the OLED for both receivers.
5. **Turn off the TX mid-drive** and the car stops (throttle failsafe).

If all five are true, the prototype is done. Everything else is v2.

## Build order (each step independently demoable)

1. **MCU ↔ MULTI-module serial link** — send hardcoded channel values, confirm
   the MULTI-module accepts them (LED behaviour, or bind a known receiver).
2. **Wheel + trigger → channels** — read pots, print to OLED.
3. **Dumbo bind + drive** — first protocol end-to-end.
4. **Radiolink bind + drive** — second protocol end-to-end. This is the
   "thesis proven" moment.
5. **Telemetry parse + display** — RSSI and RX voltage for both.
6. **Model slots + protocol switch** — 2 slots, one per protocol.
7. **Trim + throttle failsafe** — make it driveable and safe.
8. **Mechanics pass** — replace scavenged parts with printed/refined ones.

Stop after step 5 → demo. Stop after step 8 → prototype.

## Open questions / risks

| Risk | Mitigation |
|---|---|
| MULTI serial protocol quirks (timing, baud, framing) | Read `docs/` in the MULTI repo; same protocol as OpenTX — plenty of references. |
| Radiolink FHSS V1 vs V2 vs V2.1 compatibility | Confirm which receivers you own; pick one variant for the prototype, add others later. |
| Dumbo telemetry return range (~40 m) | Accept for the prototype; note as v2 RF improvement. |
| Wheel/trigger mechanics | Scavenge first, print later. Never block firmware on mechanics. |
| 4-in-1 module power draw | Verify regulator headroom; add a bulk cap on the module power rail. |
| Serial TX + telemetry RX simultaneously | Confirm MULTI serial is full-duplex or time-multiplexed; test at step 1. |

## Honest framing

The DDF-350 product spec is a **product spec**. This is a **prototype spec**.
The gap between them is ~10× the work. The prototype exists to answer one question:

> *Can one pistol-grip remote bind and drive both Dumbo and Radiolink receivers,
> with telemetry, without a PC?*

If yes, the product spec becomes worth building. If no, months saved.

---

**File placement:** repo root as `CLAUDE.md`. Keep in sync when scope changes.