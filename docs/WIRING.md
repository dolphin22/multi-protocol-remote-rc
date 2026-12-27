# Wiring

This document describes how to connect an ESP32-C3 Super Mini to a CC2500
PA/LNA module, three optional potentiometers, a status LED, and an antenna.

Pin assignments are defined in [`include/config.h`](../include/config.h) under
`namespace pins`. If you change them, update this document and the table below.

---

## Table of contents

- [Bill of materials](#bill-of-materials)
- [Pin map](#pin-map)
- [Power distribution](#power-distribution)
- [CC2500 module notes](#cc2500-module-notes)
- [SPI bus](#spi-bus)
- [TX/RX enable pins](#txrx-enable-pins)
- [Status LED](#status-led)
- [Potentiometers](#potentiometers)
- [Antenna](#antenna)
- [Bench testing](#bench-testing)
- [Troubleshooting](#troubleshooting)
- [Reference schematics](#reference-schematics)

---

## Bill of materials

| Qty | Part | Notes |
|---|---|---|
| 1 | ESP32-C3 Super Mini | USB-C, 3.3 V regulator onboard |
| 1 | CC2500 PA/LNA module | Must expose `TE` and `RE` (or `TXEN`/`RXEN`) |
| 1 | 2.4 GHz antenna | SMA or u.FL depending on module |
| 3 | 10 kΩ linear potentiometer | Optional — only for stick mode |
| 1 | LED (any color) | Optional — status indicator |
| 1 | 330 Ω resistor | Optional — LED current limit |
| 1 | USB-C cable | Power + serial |
| — | Hookup wire, 22–26 AWG | — |
| — | 100 nF ceramic capacitor | Optional — decoupling across CC2500 VDD/GND |
| — | 50 Ω dummy load | Optional — for bench testing |

The ESP32-C3 Super Mini has a 3.3 V regulator fed from USB 5 V. The CC2500
runs at **3.3 V only** — do not connect it to the 5 V rail.

---

## Pin map

All pin assignments are in `include/config.h`:

```cpp
namespace pins {
constexpr int kSck  = 4;
constexpr int kMiso = 5;
constexpr int kMosi = 6;
constexpr int kCs   = 7;
constexpr int kTe   = 10;
constexpr int kRe   = 20;
constexpr int kLed  = 8;
constexpr int kSt   = 0;
constexpr int kTh   = 1;
constexpr int kAux  = 3;
}  // namespace pins
```

### CC2500 (SPI + control)

| ESP32-C3 GPIO | Label | CC2500 pin | Direction | Notes |
|---|---|---|---|---|
| 4  | `SCK`  | `SCLK` | ESP32 → CC2500 | SPI clock, 4 MHz |
| 5  | `MISO` | `SO` (GDO1) | CC2500 → ESP32 | SPI data out |
| 6  | `MOSI` | `SI` | ESP32 → CC2500 | SPI data in |
| 7  | `CS`   | `CSn` | ESP32 → CC2500 | Active low chip select |
| 10 | `TE`   | `TXEN` or `TE` | ESP32 → module | PA enable, HIGH = TX |
| 20 | `RE`   | `RXEN` or `RE` | ESP32 → module | LNA enable, LOW = TX only |

### Status LED

| ESP32-C3 GPIO | Label | Connect to | Notes |
|---|---|---|---|
| 8 | `LED` | LED cathode via 330 Ω | Active low — see [Status LED](#status-led) |

### Potentiometers (optional)

| ESP32-C3 GPIO | Label | Connect to | ADC channel |
|---|---|---|---|
| 0 | `ST`  | Steering pot wiper | ADC1_CH0 |
| 1 | `TH`  | Throttle pot wiper | ADC1_CH1 |
| 3 | `AUX` | Aux pot wiper | ADC1_CH3 |

All three are on **ADC1**, which is safe to use while Wi-Fi is active (unlike
ADC2 on the classic ESP32). The ESP32-C3 ADC is 12-bit; the firmware averages
four samples per axis read (`Inputs::readAxis` in `src/inputs.cpp`).

---

## Power distribution

```
USB-C 5 V ──► ESP32-C3 Super Mini ──► 3.3 V rail
                                        │
                                        ├──► CC2500 module VDD (3.3 V)
                                        │
                                        ├──► Potentiometers (terminal 1)
                                        │
                                        └──► (optional) LED anode via 330 Ω
GND ────────────────────────────────────► Common ground
```

### Rules

1. **Common ground is mandatory.** The ESP32 and CC2500 must share a ground
   reference. If your CC2500 module has its own power supply, tie the grounds
   together at a single point.
2. **CC2500 at 3.3 V only.** The chip is rated 1.8–3.6 V. 5 V will damage it.
   Most PA/LNA modules have an onboard regulator, but check the silkscreen —
   if the module is labelled `3.3V` only, feed it 3.3 V directly.
3. **Decoupling.** If the CC2500 module does not have a 100 nF capacitor
   across `VDD` and `GND`, add one close to the chip. The PA draws current
   spikes during TX; without decoupling, the ESP32 can brown out.
4. **ESP32-C3 3.3 V regulator capacity.** The Super Mini's regulator can
   typically supply ~500 mA. A CC2500 PA/LNA module peaks around 100–200 mA
   during TX. Combined with the ESP32 (~100 mA active, ~300 mA peak on
   Wi-Fi), this is within budget. If you see brownouts, add a bulk capacitor
   (10–100 µF) on the 3.3 V rail.
5. **Do not power the CC2500 from a GPIO.** Even though the pin can source
   some current, the PA will brown out the chip and possibly the ESP32.

### Measure before connecting

With the USB disconnected, measure resistance from the CC2500 module's `VDD`
to `GND`. It should read several kΩ, not near-zero. A near-zero reading means
a short — do not power it.

---

## CC2500 module notes

PA/LNA CC2500 modules come in several variants. The firmware assumes the
following:

### Enable pin naming

| Silkscreen label | Function | Firmware behavior |
|---|---|---|
| `TE`, `TXEN` | PA enable | Driven HIGH for TX (`pins::kTe`) |
| `RE`, `RXEN` | LNA enable | Driven LOW for TX-only (`pins::kRe`) |
| `TXRX`, `TX/RX` | Combined enable | Usually tie HIGH or leave floating |
| `EN`, `CE` | Module enable | Tie HIGH if present |

### Single-enable variants

Some modules expose only one enable pin, usually labelled `TXEN` or `TXRX`.
For a TX-only build:

- Tie `TXEN` (or `TXRX`) HIGH.
- Leave `RE` unconnected (the firmware drives it LOW, which is harmless if
  the pin does not exist).

If the module has only `EN`, tie it HIGH and ignore both `TE` and `RE`.

### Inverted-logic variants

Some modules invert the enable logic — HIGH disables the PA. Check the module
datasheet or measure the PA current draw with `TE` HIGH vs LOW. If your module
is inverted, change `pins::kTe` handling in `src/main.cpp`:

```cpp
// Inverted PA enable (HIGH = off)
digitalWrite(pins::kTe, LOW);  // enable
```

This is a firmware change, not a wiring change. Document the module variant in
your build notes.

### Antenna connector

- **SMA** — most common on bare PA/LNA modules. Screw the antenna on before
  power.
- **u.FL / IPEX** — smaller, common on modules with an external antenna pigtail.
  The connector is fragile; do not force it.
- **Soldered wire** — some minimal modules have a wire antenna. For bench work,
  replace it with a 50 Ω dummy load rather than transmitting into a random
  wire length.

### Module-specific quirks

- **No PA/LNA (bare CC2500)** — Some modules omit the PA and LNA entirely and
  expose only the CC2500 chip. `TE` and `RE` may not exist. In that case, tie
  both pins to GND or leave the firmware to drive them (it drives `TE` HIGH
  and `RE` LOW, which is harmless if the pins are not connected). Output
  power will be ~1 dBm instead of the ~20 dBm from a PA module. Reduce the
  range expectation accordingly.
- **CC2500 with 26 MHz crystal** — standard. The init block in `src/radio.cpp`
  assumes 26 MHz. A 27 MHz crystal will shift the frequency by ~4%; the
  `freq` command can compensate but the hop table will be misaligned.
- **CC2500 with 25 MHz crystal** — very rare, usually found on older modules.
  The init block will not work correctly. Do not use these modules.

---

## SPI bus

The ESP32-C3 drives the CC2500 over SPI at **4 MHz**, `MSBFIRST`, `SPI_MODE0`:

```cpp
const SPISettings kSpiCfg(4000000, MSBFIRST, SPI_MODE0);
```

This is defined in `src/radio.cpp`. The CC2500 supports up to 10 MHz, so
4 MHz has margin for longer wires and is stable with breadboard layouts.

### Wiring

- Keep SPI wires **short** — under 10 cm for breadboard, under 20 cm for
  perfboard.
- Route `SCK` away from `MISO` if possible. Crosstalk on `SCK` is the most
  common cause of intermittent SPI failures.
- If you see `PARTNUM=FF` or `VERSION=FF` on boot, the SPI bus is not
  responding. See [Troubleshooting](#troubleshooting).

### Chip select

`CS` is driven by the firmware, not by hardware. There is only one SPI device
on the bus, so there is no address decoding. If you add a second SPI device
later, you must add a second CS pin and update `Radio::csLow`/`csHigh` to
select the correct device.

### SPI mode

`SPI_MODE0` means CPOL=0, CPHA=0: clock idles low, data sampled on the rising
edge. The CC2500 datasheet section 10 specifies this mode. If you change it,
the chip will not respond reliably.

---

## TX/RX enable pins

The firmware is **TX-only**. It sets `TE` HIGH and `RE` LOW at the end of
`setup()`:

```cpp
digitalWrite(pins::kTe, HIGH);  // PA on
// pins::kRe stays LOW from setup() — LNA off
```

### Why both pins

A CC2500 PA/LNA module typically has two independent enables:

- `TE` enables the power amplifier for transmission.
- `RE` enables the low-noise amplifier for reception.

This firmware never receives, so `RE` stays LOW. If your module ties `TE` and
`RE` to a single enable pin internally (some do), both being driven will
conflict — check the module schematic. In that case, tie the combined pin
HIGH externally and disconnect `pins::kRe` from the module.

### Timing

`TE` is set HIGH once at boot and stays HIGH for the entire runtime. The
firmware does not toggle it per frame. This means the PA is enabled even
between transmissions, which is fine for a bench TX but **wastes power** and
**generates heat** if the module has a linear PA.

For battery-powered builds, a future feature could toggle `TE` around each
transmission:

```cpp
digitalWrite(pins::kTe, HIGH);
delayMicroseconds(50);   // PA settle
// ... transmit ...
digitalWrite(pins::kTe, LOW);
```

This is not implemented. Do not add it without verifying the module's PA
settle time — too short a settle will clip the start of the packet.

### Current draw

With `TE` HIGH continuously:

- Bare CC2500: ~10–15 mA idle, ~20–30 mA during TX.
- PA/LNA module at `0x50` power: ~30 mA idle, ~80 mA during TX.
- PA/LNA module at `0x7F` power: ~50 mA idle, ~200 mA during TX.

The USB port can supply 500 mA, so all of these are fine for bench work. For
battery builds, consider toggling `TE` as above.

---

## Status LED

The LED is **active low**: it is on when the GPIO is driven LOW, off when
driven HIGH. This matches the typical wiring where the LED cathode goes to
the GPIO and the anode goes to 3.3 V through a resistor.

### Wiring

```
3.3 V ──► 330 Ω ──► LED anode ──► LED cathode ──► GPIO 8
```

Or, if your LED is oriented the other way (anode to GPIO, cathode to GND):

```
GPIO 8 ──► 330 Ω ──► LED anode ──► LED cathode ──► GND
```

Either works, but the firmware assumes **active low** (GPIO LOW = LED on).
The second wiring produces inverted behavior. Choose one and be consistent.

### Firmware behavior

```cpp
digitalWrite(pins::kLed, arm.armed() ? LOW : (millis() / 250) & 1);
```

- **ARMED** — LED solid on (GPIO LOW).
- **Not armed** (DISARMED or ARMING) — LED blinks at 2 Hz.

The blink is a 250 ms half-period: `(millis() / 250) & 1` alternates between
0 (LED off, GPIO HIGH) and 1 (LED on, GPIO LOW).

### No LED

The LED is optional. If you do not install one, the GPIO is still driven, but
nothing is connected. The firmware behavior is unchanged.

### LED color

Any color works. Green is conventional for "armed" but the firmware does not
care. If you use a blue LED, note that it has a higher forward voltage
(~3 V) and may be dim with a 330 Ω resistor at 3.3 V. Use 100 Ω for blue/white
LEDs.

---

## Potentiometers

Potentiometers are optional. The firmware defaults to **serial mode**, where
`t` and `s` commands drive the channels. To use pots, send `pot` over serial.
The firmware then reads the three ADC pins every frame and prints millivolt
readings every 500 ms for calibration.

### Wiring

Standard 3-terminal voltage divider:

```
3.3 V ──┬── pot terminal 1 (one end)
        │
        ├── pot wiper ──► GPIO (0, 1, or 3)
        │
GND  ───┴── pot terminal 3 (other end)
```

- **Terminal 1** to 3.3 V.
- **Terminal 3** to GND.
- **Wiper** to the GPIO.

The wiper voltage sweeps from 0 V (at one end) to 3.3 V (at the other),
depending on position. The firmware maps this to channel values `170..1876`
with midpoint `1023`.

### Pot type

Use **10 kΩ linear-taper** (B-taper) potentiometers. Log-taper (A-taper) pots
are designed for audio and produce a non-linear response that the firmware's
linear mapping will not correct. The `expo` field can shape the curve, but
it is not a substitute for a linear pot.

### Orientation

The firmware assumes the wiper voltage increases as the stick moves from
"minimum" to "maximum". If your pot is wired backwards, either swap terminal
1 and terminal 3, or set `reverse = true` in the `Axis` config:

```cpp
inputs.st = {pins::kSt, 100, 1500, 2900, true, 30, 0.0f};
//                                      ^^^^ reverse
```

### Wiring length

ADC wires pick up noise. Keep pot wires under 20 cm for reliable readings. If
you need longer wires, add a 100 nF capacitor from the wiper to GND at the
ESP32 end. This forms an RC low-pass filter with the pot's impedance and
smooths the reading.

### Pull-ups

The ESP32-C3 ADC pins have internal pull-ups that are **disabled** by default
in `analogReadMilliVolts`. If a pot is disconnected, the pin floats and reads
noise. There is no firmware-level detection of a disconnected pot — the
reading will just be random. If you need disconnect detection, add a small
pulldown resistor (100 kΩ) from each wiper to GND and check for near-zero
readings in the firmware.

### Shared ground

The potentiometers must share a ground with the ESP32 and CC2500. Route the
ground return from all three pots to a single point on the ESP32's GND pin,
not daisy-chained through the CC2500's ground. This prevents ground bounce
from the PA from corrupting the pot readings.

---

## Antenna

### Before powering up

**Always attach the antenna before applying power.** Transmitting into an
open load causes the PA to reflect power back into its output stage, which
can damage the PA over time. The damage is cumulative and often not
immediately obvious — the module works for a while, then fails.

### Antenna type

| Type | Notes |
|---|---|
| 2.4 GHz dipole (SMA) | Standard, works well |
| 2.4 GHz monopole with ground plane | Good for compact builds |
| 2.4 GHz ceramic chip antenna | Low gain (~0 dBi), use for very small builds |
| Wire antenna (quarter-wave) | ~31 mm for 2.4 GHz, adequate for bench work |
| 50 Ω dummy load | **For bench testing only** — no radiation |

### Dummy load for bench testing

For extended bench work, use a 50 Ω dummy load instead of an antenna. This:

- Prevents the PA from reflecting power back.
- Avoids interfering with nearby devices.
- Avoids legal issues with unlicensed transmission.
- Gives you a stable load for measuring power (with an RF power meter).

A dummy load is a 50 Ω resistor rated for at least 1 W. It can be as simple
as a BNC/SMA terminator, or a 50 Ω chip resistor soldered to a connector.

### Antenna connection

- **SMA** — screw the connector on finger-tight. Do not over-tighten with a
  wrench; SMA is rated for a limited number of mate cycles and can be damaged
  by excessive torque.
- **u.FL / IPEX** — press straight down until it clicks. Do not twist. Do not
  pull on the cable; the connector is rated for a limited number of mate
  cycles (often 30 or fewer).
- **Soldered** — use a short, thick wire and keep the ground return as short as
  possible. A long ground wire makes the antenna ineffective.

### Antenna placement

- Keep the antenna away from metal objects (the ESP32's USB connector, the
  battery, your hand during testing).
- Do not coil the antenna cable — this detunes the antenna.
- For range testing, point the antenna vertically. Most 2.4 GHz antennas are
  polarized vertically; matching the receiver's polarization maximizes range.

---

## Bench testing

### First power-up sequence

1. **Disconnect everything** except the ESP32 (USB only). Confirm it boots
   and prints `CC2500 not found` because the CC2500 is not connected yet.
   The firmware retries `radio.init()` every second.
2. **Connect the CC2500** with `TE` and `RE` disconnected. Confirm it prints
   `CC2500 PARTNUM=80 VERSION=04`. This verifies SPI is working.
3. **Connect `TE`** (PA enable). Confirm nothing smokes — check the module
   temperature after 30 s. If it gets hot, `TE` is inverted or the module has
   a fault.
4. **Connect `RE`** (LNA enable, driven LOW). Confirm `TE` HIGH and `RE` LOW
   on a multimeter.
5. **Attach the antenna or a dummy load.** Confirm the firmware prints
   `ARMED` after 3 s.
6. **Send `diag`** and check the output:
   ```
   during=13 after=01 txbytes=0 TE=1 RE=0 freq=0
   ```
   - `during=13` — MARCSTATE was TX after `send()` returned. Good.
   - `after=01` — MARCSTATE settled to IDLE. Good.
   - `txbytes=0` — FIFO drained. Good.
   - `TE=1` — PA enable is HIGH. Good.
   - `RE=0` — LNA enable is LOW. Good.
7. **Send `status`** to see the full state.

### Instrument checks

If you have a multimeter, verify:

| Point | Expected | Notes |
|---|---|---|
| ESP32 3.3 V pin | 3.3 V ± 5% | Regulated from USB |
| CC2500 VDD | 3.3 V ± 5% | Same rail as ESP32 3.3 V |
| `TE` pin | ~3.3 V (HIGH) | When powered |
| `RE` pin | ~0 V (LOW) | When powered |
| `CS` pin | ~3.3 V (idle) | HIGH between SPI transactions |
| `SCK` pin | ~0 V (idle) | LOW between transactions |
| `LED` pin | Toggling 0/3.3 V at 2 Hz | When not armed |

### Power measurement

If you have a USB power meter:

- Idle, disarmed: expect ~40–60 mA total (ESP32 + CC2500 at default power).
- Transmitting, armed: expect ~100–150 mA total at `power 50`.
- Transmitting, armed at `power 7F`: expect ~200–300 mA total.

If the current draw is much lower than expected while transmitting, the PA
is not enabled (`TE` not HIGH) or the module is not powered correctly. If it
is much higher, the module may have a fault or `TE` and `RE` are conflicting.

### RF measurement

If you have an RF power meter and a dummy load:

- At `power 50` (default), expect ~0 to +5 dBm at the SMA connector for a
  PA module.
- At `power 7F`, expect +15 to +20 dBm.

For a bare CC2500 without PA, expect ~0 dBm regardless of `power` setting
above `0x50` — the higher PATABLE values are ignored by the bare chip.

---

## Troubleshooting

### `CC2500 PARTNUM=FF VERSION=FF` on boot

SPI is not responding. Check:

- `CS` pin connected to the module's `CSn`, not `CS` (some modules label it
  differently).
- `SCK`, `MISO`, `MOSI` are not swapped. A common mistake is to swap `MISO`
  and `MOSI` — the CC2500's `SO` is `MISO`, `SI` is `MOSI`.
- Module power is present and at 3.3 V.
- Ground is common between ESP32 and CC2500.
- SPI wires are short and not crosstalking.
- Module's `EN` or `CE` pin (if present) is tied HIGH.

### `CC2500 PARTNUM=80 VERSION=00` or `VERSION=FF`

The chip is responding, but the version register reads invalid. This is
usually a reset timing issue. The firmware strobes `SRES` and waits 2 ms
before reading `PARTNUM`. If the module has a slow-starting regulator or a
large decoupling capacitor, this may not be enough. Try adding a 10 ms delay
in `Radio::init()` after `strobe(kSres)`:

```cpp
strobe(kSres);
delay(10);   // was 2
```

### `radio: MARCSTATE=SLEEP, reinit` repeatedly

The CC2500 is going to sleep between frames. This is normally benign (the
chip enters SLEEP after an idle timeout), but the firmware's health check
treats SLEEP as a wedge. The reinit brings it back, but it will sleep again.

This is a known limitation. If you see this message in normal operation, the
health check is too aggressive. Adjust `cfg::kHealthCheckMs` or change the
health check to look for a different state (e.g. `0x00` and `0x11` combined,
or only flag SLEEP after a longer idle period). The proper fix is to keep the
chip in IDLE between frames instead of letting it sleep — but that costs
power. Do not change this without understanding the trade-off.

### `ARMED` never appears

The arming sequence requires throttle neutral for 3 seconds. In serial mode,
`cmd_thr` is 0 at boot, so this should succeed after 3 s. Check:

- The firmware prints `arming: throttle neutral` at boot. If it does not, the
  arming sequence did not start.
- In pot mode, the throttle pot may be off-center. Move it to neutral and
  hold for 3 s.
- The LED is blinking 2 Hz during `ARMING`. If it is solid, the firmware is
  already `ARMED` and you are looking at the wrong thing.
- Send `status` to see the current state.

### LED does not light up

- Check the LED orientation. Active low means the cathode goes to the GPIO.
  If you wired the anode to the GPIO, the LED will be inverted.
- Check the 330 Ω resistor is present. Without it, the LED may have burned
  out on the first frame.
- Check `pins::kLed` in `include/config.h` matches the GPIO you wired to.
- If the LED is blue or white, the forward voltage may be too high for a
  330 Ω resistor at 3.3 V. Use 100 Ω.

### Pot readings are noisy or jumpy

- Add 100 nF capacitors from each wiper to GND.
- Shorten the pot wires.
- Use shielded wire if the run is long.
- Increase `deadband` in the `Axis` config to filter small noise.
- Do not route pot wires near the antenna or the CC2500.

### Pot readings are inverted

- Swap terminal 1 and terminal 3 on the pot, **or**
- Set `reverse = true` in the `Axis` config.

### Module gets hot during operation

- Check `TE` and `RE` are not both HIGH. The firmware drives `TE` HIGH and
  `RE` LOW; if your module has a single combined enable pin and both are
  connected, they may conflict.
- Check the antenna is connected. Transmitting into an open load causes
  reflected power that heats the PA.
- Check the module's power is within spec. Some modules require 3.3 V but
  draw more than 500 mA at full power — exceeding the ESP32's regulator
  capacity.
- Lower the power setting: `power 50` is the default; `power 7F` is highest.

### Range is short

- Confirm the antenna is attached and oriented vertically.
- Confirm both ends (TX and RX) are on the same antenna polarization.
- Try `power 97`, `power 6E`, `power 7F` to increase output. Note that
  increasing power can cause receiver overload at short range — use the
  lowest power that gives reliable range.
- Try `freq` offsets to account for crystal mismatch between TX and RX.
  A common range is `-30` to `+30`; the `sweep` command automates this.
- Check the antenna connection — a poorly seated SMA connector can lose 10 dB.

### `sweep` finds no frequency

The sweep steps `FSCTRL0` from -100 to +100 in increments of 10 over 30
seconds. If the receiver never links at any setting, the crystal mismatch
may be larger than ±100. Or the receiver is bound to a different TX ID.

Verify the receiver is bound to this TX's ID. The `ID=` line at boot shows
the ID. Some receivers require the TX to transmit the bind packet, which
this firmware does not implement — see
[PROTOCOL.md](PROTOCOL.md#deviations-from-mpm).

---

## Reference schematics

### Minimal TX (CC2500 only, no pots)

```
                      ┌──────────────────────┐
                      │   ESP32-C3 Super     │
                      │        Mini          │
                      │                      │
            ┌─────────┤ GPIO 4  (SCK)        │
            │         │                      │
            │         │ GPIO 5  (MISO)       │
            │         │                      │
            │         │ GPIO 6  (MOSI)       │
            │         │                      │
            │         │ GPIO 7  (CS)         │
            │         │                      │
            │         │ GPIO 10 (TE)         │
            │         │                      │
            │         │ GPIO 20 (RE)         │
            │         │                      │
            │         │ GPIO 8  (LED) ──► 330 Ω ──► LED cathode
            │         │                      │             LED anode ──► 3.3 V
            │         │ 3.3V ──► CC2500 VDD  │
            │         │ GND  ──► CC2500 GND  │
            │         └──────────────────────┘
            │
            ▼
    ┌──────────────────┐
    │  CC2500 PA/LNA   │
    │     module       │
    │                  │
    │ SCLK ◄── SCK     │
    │ SO   ──► MISO    │
    │ SI   ◄── MOSI    │
    │ CSn  ◄── CS      │
    │ TXEN ◄── TE      │
    │ RXEN ◄── RE      │
    │ VDD  ◄── 3.3 V   │
    │ GND  ◄── GND     │
    │ ANT  ──► antenna │
    └──────────────────┘
```

### Full TX with potentiometers

Add three pots:

```
    3.3 V
     │
     ├── pot 1 terminal 1 ────┐
     │                        │
     │  GPIO 0 (ST) ◄── wiper │  Steering
     │                        │
     ├── pot 1 terminal 3 ────┘
     │
     │  (repeat for TH on GPIO 1 and AUX on GPIO 3)
     │
    GND
```

Each pot: terminal 1 to 3.3 V, terminal 3 to GND, wiper to GPIO.

### Antenna options

```
Module SMA ──────► screw-on dipole antenna
Module u.FL ─────► pigtail to SMA ──────► dipole antenna
Module solder ───► 31 mm wire (quarter wave) + short ground return
Module dummy ────► 50 Ω resistor rated ≥ 1 W ──► connector
```

---

## Bill of materials — detailed

For a complete build, order:

| Item | Quantity | Suggested source | Notes |
|---|---|---|---|
| ESP32-C3 Super Mini | 1 | AliExpress, Amazon | Check pin count — some variants have fewer GPIOs |
| CC2500 PA/LNA module | 1 | AliExpress ("CC2500 PA LNA 2.4G") | Verify it has `TE` and `RE` pins |
| 2.4 GHz antenna | 1 | Any 2.4 GHz SMA antenna | Match the module's connector |
| 10 kΩ linear pots | 3 | Local electronics store | B-taper, not A-taper |
| LEDs | 2–3 (spares) | Local electronics store | Any color, 5 mm or 3 mm |
| 330 Ω resistors | 5 | Local electronics store | ¼ W is fine |
| 100 nF ceramic capacitors | 5 | Local electronics store | Decoupling |
| 10 µF electrolytic capacitor | 1 | Local electronics store | Optional, for bulk decoupling |
| Hookup wire (22–26 AWG) | 1 spool | Local electronics store | Silicone-insulated is easiest to work with |
| USB-C cable | 1 | — | Data + power, not power-only |
| 50 Ω dummy load | 1 | RF supplier | SMA terminator, ≥ 1 W |
| SMA connector (if needed) | 1 | RF supplier | For the dummy load |

---

## Safety

- **Attach the antenna before powering up.** This is the single most important
  rule.
- **Use a dummy load for extended bench work.** Reduces radiation and
  protects the PA.
- **Do not touch the antenna during transmission.** RF burns are possible at
  high power, and your hand detunes the antenna.
- **Check module temperature after the first 30 s.** If it is hot, something
  is wrong — disconnect power immediately.
- **Do not exceed 3.3 V on the CC2500.** 5 V will damage the chip.
- **Common ground is mandatory.** Missing ground can cause the SPI bus to
  float and the radio to behave unpredictably.
- **Keep the USB cable connected during bench work.** A drained battery at
  the wrong moment is harder to debug than a USB-powered setup.

---

## References

- [ESP32-C3 datasheet](https://www.espressif.com/sites/default/files/documentation/esp32-c3_datasheet_en.pdf) —
  pin functions, ADC characteristics, power consumption
- [ESP32-C3 Super Mini schematic](https://github.com/) — varies by
  manufacturer; check your specific board's pinout
- [CC2500 datasheet](https://www.ti.com/lit/ds/symlink/cc2500.pdf) — SPI
  timing, register descriptions, PA/LNA application circuits
- [CC2500 Errata](https://www.ti.com/lit/er/swrz020/swrz020.pdf) — known
  issues and workarounds
- [DIY-Multiprotocol-TX-Module wiki](https://github.com/pascallanger/DIY-Multiprotocol-TX-Module/wiki) —
  module pinouts, antenna guidance