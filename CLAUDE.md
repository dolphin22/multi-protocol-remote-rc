# CLAUDE.md

> Project context file for Claude. Read this before making any changes.

## Project

**Name:** `multi-protocol-remote-rc` — minimal multi-protocol surface RC remote prototype
**Type:** Embedded firmware + scavenged/printed hardware prototype
**One-sentence thesis:** A pistol-grip controller built on an ESP32-C3 that drives a
CC2500 RF module directly, so wheel + trigger + 2 buttons can bind and drive both a
Dumbo receiver and a Radiolink receiver, with RX voltage on a tiny screen.

## The unlock

We are **not** using the DIY-Multiprotocol-TX-Module firmware at runtime. We drive a
**CC2500 directly from the ESP32-C3 over SPI** and implement the Dumbo and Radiolink
air protocols ourselves.

The `pascallanger/DIY-Multiprotocol-TX-Module` repo is now a **protocol reference**,
not a firmware dependency. Use it to learn: FHSS hopping sequence, packet format,
bind handshake, telemetry layout, timing. Do not treat it as a black box we call.

This is the harder path than using a pre-built MULTI-module, but it gives full control
over the RF layer and keeps the BOM tiny. The protocol implementation **is** the project.

If only Dumbo works, we have built a DDF-350 clone. **Both protocols working on the
same CC2500 is the reason this project exists.**

## Prototype scope — hardware

| Layer | Minimal choice |
|---|---|
| Control input | 1× steering pot + 1× throttle pot (scavenged from a dead pistol radio) |
| MCU | ESP32-C3 dev board (e.g. ESP32-C3-DevKitM-1) |
| RF | 1× CC2500 module, wired to ESP32-C3 over SPI + GDO0/GDO2 |
| Display | 0.96" 128×64 I2C OLED (mono, ~$2) |
| Inputs | 1× rotary encoder + 2 tactile buttons (bind, back) |
| Power | 2S LiPo + 3.3V regulator (USB power OK for bench) |
| Mechanism | Reuse wheel + trigger from a dead surface radio, or 3D print + pots |

**CC2500 wiring (ESP32-C3):** SPI (SCLK, MOSI, MISO, CSN), GDO0 → GPIO (packet /
sync interrupt), GDO2 optional, 3.3V + GND. Keep the CC2500 antenna clear of the OLED
and the ESP32-C3 antenna.

**BOM:** ~$25–40 depending on whether the CC2500 module and pistol-radio donor are
scavenged.

**Mechanics rule:** scavenge first, print later. Do not let mechanics block firmware.
Take the fast path (gut a dead pistol radio) for the prototype.

## Prototype scope — firmware (5 things only)

1. **Read wheel + trigger** (ESP32-C3 ADC), map to CH1 + CH2, apply trim.
2. **Read 2–3 buttons** — bind, protocol-select, back.
3. **Drive the CC2500 over SPI** — init, set channel/frequency, TX/RX FIFO, GDO0
   interrupt handling, RSSI read.
4. **Implement Dumbo and Radiolink protocols** — FHSS hop sequence, packet framing,
   bind handshake, telemetry parsing. Selectable per model slot.
5. **Parse telemetry from the RX packets** — RSSI and RX voltage, show on OLED.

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
| Per-channel failsafe UI | Set throttle failsafe at bind | After you've lost a car |
| PPM in/out, trainer, head tracking | Not needed to prove anything | Never for this prototype |
| USB-C DFU, updateable stack | Use the ESP32-C3's native USB/OTA later | After the prototype drives |
| Bind/protocol wizard | A 3-item menu is enough | After a second person tries it |
| Servo monitor | OLED trim bars are enough | After mixes exist |
| Idle alarm, auto power-off | Bench prototype | After it's handheld |
| Low-TX-battery alarm | Show voltage; that's enough | Same |
| Extra RF chips (A7105, NRF24, CYRF) | CC2500 only for Dumbo + Radiolink | After both protocols drive |

## Must-keep list (and why)

| Keep | Justification |
|---|---|
| Both protocols working on one CC2500 | The only reason the project exists. |
| Model switch between protocols | Proves the multi-protocol thesis at user level, not just RF level. |
| Bind from the remote | Without it, it's a bench toy. Must bind Dumbo and Radiolink without a PC. |
| RX voltage + RSSI telemetry | Proves the telemetry parser works across two protocols. |
| Throttle failsafe | Safety. Non-negotiable even for a prototype. |
| TX battery voltage | Cheap, prevents killing a LiPo during testing. |
| Trim on steering + throttle | Without trim, a real car is undriveable. |
| Wheel + trigger | Must feel like a surface remote, not a stick radio. |

## Architecture hints for Claude

- **Layering:** `hal/` (ESP32-C3 ADC, OLED, buttons, timers) → `rf/` (CC2500 SPI
  driver: init, FIFO, GDO0 ISR, RSSI) → `proto/` (Dumbo + Radiolink protocol
  modules, each implementing the same vtable) → `model/` (3 model slots, trim,
  protocol choice) → `ui/` (home screen + 3-item menu) → `app/`.
- **CC2500 driver is the core hardware abstraction.** Wrap it behind a small API:
  `cc2500_init()`, `cc2500_set_freq()`, `cc2500_tx()`, `cc2500_rx()`,
  `cc2500_read_rssi()`. Protocol code never touches SPI directly.
- **Protocol vtable** — each protocol module implements:
  `bind()`, `set_channels()`, `poll_telemetry()`, `capabilities()`.
  Dumbo and Radiolink are sibling modules; the app picks one per model slot.
- **Timing is protocol-critical.** FHSS hopping and packet timing must be driven by
  ESP32-C3 hardware timers, not `delay()`. Use GDO0 interrupts for TX/RX completion.
- **Telemetry struct** — one normalised struct populated from RX packets:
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
- Do **not** call the MULTI-module serial protocol — there is no MULTI-module in this
  build. The MULTI repo is a reference only.

## Success criteria — prototype is done when

A user can:

1. **Bind a Dumbo receiver** using only the remote (no PC, no second radio).
2. **Drive a Dumbo car** with wheel + trigger, trims adjusted from the UI.
3. **Switch to the Radiolink slot**, bind a Radiolink receiver, and drive it.
4. **See RX voltage and RSSI** on the OLED for both receivers.
5. **Turn off the TX mid-drive** and the car stops (throttle failsafe).

If all five are true, the prototype is done. Everything else is v2.

## Build order (each step independently demoable)

1. **ESP32-C3 ↔ CC2500 SPI link** — init the chip, read the part number / version
   register, confirm SPI comms. Then TX a carrier and confirm with an SDR or a
   second CC2500.
2. **Wheel + trigger → channels** — read pots, print to OLED.
3. **Dumbo bind + drive** — first protocol end-to-end, implemented on top of the
   CC2500 driver.
4. **Radiolink bind + drive** — second protocol end-to-end on the same CC2500.
   This is the "thesis proven" moment.
5. **Telemetry parse + display** — RSSI and RX voltage for both.
6. **Model slots + protocol switch** — 2 slots, one per protocol.
7. **Trim + throttle failsafe** — make it driveable and safe.
8. **Mechanics pass** — replace scavenged parts with printed/refined ones.

Stop after step 5 → demo. Stop after step 8 → prototype.

## Open questions / risks

| Risk | Mitigation |
|---|---|
| **Protocol implementation from scratch** — FHSS hop sequence, packet format, bind handshake for Dumbo and Radiolink | Read the MULTI repo's protocol source and `docs/`. Use an SDR (or a second CC2500 + sniffer) to confirm your TX matches the real radio. Start with Dumbo (simpler), then Radiolink. |
| Radiolink FHSS V1 vs V2 vs V2.1 receiver compatibility | Confirm which receivers you own; pick one variant for the prototype, add others later. |
| CC2500 SPI timing / GDO0 ISR latency on ESP32-C3 | Keep the ISR minimal; do protocol state machine in a task. Watch for SPI contention with the OLED. |
| CC2500 TX/RX switching latency | Budget it in the hop timing; test with a real receiver early. |
| Dumbo telemetry return range (~40 m) | Accept for the prototype; note as v2 RF improvement. |
| Wheel/trigger mechanics | Scavenge first, print later. Never block firmware on mechanics. |
| CC2500 power draw + 3.3V rail noise | Bulk cap + ferrite on the module power rail; keep RF and digital grounds tidy. |
| ESP32-C3 antenna interference with CC2500 | Keep the CC2500 antenna away from the ESP32-C3 antenna; test range before trusting it. |

## Honest framing

The DDF-350 product spec is a **product spec**. This is a **prototype spec**.
Driving CC2500 directly means we own the RF protocol layer — that is the biggest
single risk in the project, and it is not optional if we want both Dumbo and
Radiolink on one chip.

The prototype exists to answer one question:

> *Can one pistol-grip ESP32-C3 + CC2500 remote bind and drive both Dumbo and
> Radiolink receivers, with telemetry, without a PC?*

If yes, the product spec becomes worth building. If no, months saved.

---

**File placement:** repo root as `CLAUDE.md`. Keep in sync when scope changes.