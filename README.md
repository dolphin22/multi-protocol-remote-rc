# dumborc-tx

[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)
[![Platform: ESP32-C3](https://img.shields.io/badge/Platform-ESP32--C3-orange.svg)](https://www.espressif.com/)
[![Protocol: DumboRC](https://img.shields.io/badge/Protocol-DumboRC-green.svg)](docs/PROTOCOL.md)

ESP32-C3 firmware that turns a CC2500 PA/LNA module into a DumboRC-compatible
radio transmitter. Drive throttle and steering from a computer over USB serial
or from analog potentiometers, with a safe arming sequence, frequency tuning,
and RF diagnostics.

---

## Features

- **DumboRC protocol** over CC2500, ported from the
  [DIY-Multiprotocol-TX-Module](https://github.com/pascallanger/DIY-Multiprotocol-TX-Module)
- **Two input modes**
  - *Serial* — throttle and steering from a host over USB CDC
  - *Potentiometer* — analog sticks with calibration, deadband, and expo
- **Safe arming** — RF starts at boot; throttle held neutral until 3 s arming completes
- **Throttle clamp** — configurable `limit` on serial throttle commands
- **Automatic throttle timeout** — returns to neutral after 2 s with no command
- **RF diagnostics** — one-frame `diag`, frequency sweep, TX-byte counter
- **Radio health check** — automatic CC2500 reinit if the chip wedges
- **Stable per-board ID** — derived from the ESP32 efuse MAC
- **No globals, no `delay()` in the RF loop** — structured for maintenance

---

## Hardware

| Part | Notes |
|---|---|
| ESP32-C3 Super Mini | USB-C, 3.3 V regulator onboard |
| CC2500 PA/LNA module | Must expose `TE` and `RE` enable pins |
| 3 × 10 kΩ linear pots | Optional — only for stick mode |
| 2.4 GHz antenna | **Required** — never transmit without a load |
| USB-C cable | Power + serial |

### Pin map

| Function | GPIO | Notes |
|---|---|---|
| SPI SCK  | 4  | CC2500 `SCLK` |
| SPI MISO | 5  | CC2500 `SO` (GDO1) |
| SPI MOSI | 6  | CC2500 `SI` |
| SPI CS   | 7  | CC2500 `CSn` (active low) |
| TX enable (`TE`) | 10 | HIGH = TX |
| RX enable (`RE`) | 20 | LOW = TX only |
| Status LED | 8 | Active low, solid when ARMED |
| Steering pot | 0 | ADC1_CH0 |
| Throttle pot | 1 | ADC1_CH1 |
| Aux pot      | 3 | ADC1_CH3 |

Full wiring notes, including CC2500 module variations and potentiometer
diagrams, are in [docs/WIRING.md](docs/WIRING.md).

---

## Build

### PlatformIO (recommended)

```bash
pio run -t upload
pio device monitor
```

### Arduino IDE

1. Install the **ESP32** board package via Boards Manager.
2. Select board **ESP32C3 Dev Module**.
3. Set **USB CDC On Boot: Enabled**.
4. Copy `include/*.h` and `src/*.cpp` into a sketch folder with `src/main.cpp`
   renamed to `main.ino`, or install the **PlatformIO** extension and open the
   project directly.
5. Upload and open the serial monitor at **115200 baud**.

### First boot

```
CC2500 PARTNUM=80 VERSION=04
ID=A1B2C3D4 idx=7
arming: throttle neutral
ARMED
```

- `PARTNUM=80 VERSION=04` confirms the CC2500 is responding over SPI.
- `ID=...` is derived from the ESP32 efuse MAC — stable across reflashes.
- The firmware enters `ARMING` automatically at boot. Keep throttle neutral
  for 3 s, then it prints `ARMED` and the LED turns solid.

---

## Usage

### Serial mode (default)

The transmitter starts in `DISARMED` → `ARMING`. Once `ARMED`, drive the
channels with `t` and `s`:

```bash
# Ramp throttle to 25 % and hold
t 25
sleep 1
t 25
sleep 1
t 25
sleep 1
t 0

# Steering: -100 = full left, +100 = full right
s -40
```

Serial throttle **times out after 2 s** of no new `t` command and returns to
neutral. Send `t` at least every 2 s to hold a position.

### Potentiometer mode

```bash
pot
```

The firmware prints live millivolt readings every 500 ms:

```
mV st=812 th=1498 aux=1502
```

Use those to calibrate the `min_mv`, `mid_mv`, `max_mv`, `deadband`, and `expo`
fields of `inputs.st`, `inputs.th`, and `inputs.aux` in `src/main.cpp`. See
[docs/CALIBRATION.md](docs/CALIBRATION.md) for the full procedure.

### Command reference

Type `help` in the serial monitor for the built-in list. Summary:

| Command | Description |
|---|---|
| `protocol <dumbo\|radiolink>` | Switch receiver family (disarms; not saved across reboot) |
| `arm` / `disarm` | Start / stop the arming sequence |
| `t <n>` | Throttle `-100..100` (serial mode, armed only) |
| `s <n>` | Steering `-100..100` |
| `limit <n>` | Clamp serial throttle to ±n (default 30) |
| `pot` / `serial` | Switch input source (always disarms) |
| `status` | State, mode, freq, power, throttle, steering, counters |
| `stats` | Frame and error counters |
| `diag` | Send one frame, report MARCSTATE, TXBYTES, TE/RE pins |
| `freq <n>` | FSCTRL0 offset `-127..127` |
| `sweep` / `stopsweep` | Frequency sweep `-100..100` |
| `power <hex>` | PATABLE byte `50`, `97`, `6E`, or `7F` |
| `x` | Zero throttle and steering immediately |

Full reference, including error messages and examples, in
[docs/COMMANDS.md](docs/COMMANDS.md).

---

## Documentation

| Document | Contents |
|---|---|
| [docs/WIRING.md](docs/WIRING.md) | Pin map, CC2500 module notes, power, antenna, pot wiring |
| [docs/CALIBRATION.md](docs/CALIBRATION.md) | Pot calibration, deadband, expo, reverse |
| [docs/PROTOCOL.md](docs/PROTOCOL.md) | Packet layout, hop table, PRNG, CC2500 registers |
| [docs/COMMANDS.md](docs/COMMANDS.md) | Full serial command reference |
| [CONTRIBUTING.md](CONTRIBUTING.md) | Coding standards, commit style, PR checklist |
| [CHANGELOG.md](CHANGELOG.md) | Version history |

---

## Safety

This firmware drives a real RF transmitter. Before connecting an aircraft:

- **Always attach the antenna before powering up.** Transmitting into an open
  load can damage the PA.
- **Verify arming.** The LED is solid only when `ARMED`. If it is blinking, the
  transmitter is not sending throttle.
- **Start with `limit 20`.** Keep throttle authority low until you trust the
  setup, then raise it deliberately.
- **Watch the throttle timeout.** A lost host connection returns throttle to
  neutral after 2 s. Do not rely on this alone — also configure failsafe on
  the receiver.
- **Bench test with a dummy load.** A 50 Ω dummy load is safer than an antenna
  for extended bench work.
- **The TX always transmits.** There is no "stop transmitting" state. Configure
  a failsafe on the receiver side that puts the model in a safe condition if
  the link is lost.

---

## Repository layout

```
dumborc-tx/
├── README.md
├── LICENSE
├── CONTRIBUTING.md
├── CHANGELOG.md
├── CODE_OF_CONDUCT.md
├── .gitignore
├── .clang-format
├── platformio.ini
├── docs/
│   ├── WIRING.md
│   ├── CALIBRATION.md
│   ├── PROTOCOL.md
│   └── COMMANDS.md
├── include/
│   ├── config.h
│   ├── protocol.h
│   ├── radio.h
│   ├── inputs.h
│   ├── arm.h
│   └── commands.h
└── src/
    ├── main.cpp
    ├── protocol.cpp
    ├── radio.cpp
    ├── inputs.cpp
    ├── arm.cpp
    └── commands.cpp
```

| Module | Responsibility |
|---|---|
| `protocol.*` | Packet assembly, hop table, PRNG, checksum |
| `radio.*` | CC2500 SPI driver, register set, health check |
| `inputs.*` | Potentiometer read, deadband, expo, reverse |
| `arm.*` | Disarmed / arming / armed state machine |
| `commands.*` | Serial line reader, table-driven command dispatch |
| `config.h` | Pin map and compile-time defaults |
| `main.cpp` | Wiring of the above, `setup()` and `loop()` |

---

## Contributing

Pull requests are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md) for coding
standards, commit conventions, and the testing checklist. All changes to the
wire format must be cross-checked against the MPM reference and documented in
[docs/PROTOCOL.md](docs/PROTOCOL.md).

---

## License

GPL-3.0-or-later. Portions derived from
[DIY-Multiprotocol-TX-Module](https://github.com/pascallanger/DIY-Multiprotocol-TX-Module)
(GPLv3). See [LICENSE](LICENSE).

---

## Credits

- Protocol reverse-engineering: Pascal Langer and the MPM contributors
- CC2500 register set: Texas Instruments datasheet
- ESP32-C3 Arduino core: Espressif
## OLED, encoder and buttons

All optional; the TX works without them.

| Signal | Connect to |
|---|---|
| I2C SDA / SCL | GPIO9 / GPIO21 |
| SSD1306 128x64 | I2C `0x3C` |
| PCF8574 | I2C `0x20` (A0-A2 to GND) |
| Encoder A, B, switch | PCF8574 P0, P1, P2 to GND |
| Bind, Back buttons | P3, P4 to GND |
| Aux1, Aux2 switches | P5, P6 to GND |
| TX battery (2S max) | GPIO3 via 100k (top) / 27k (bottom) |

Power both I2C boards from 3V3. The aux pot on GPIO3 is gone.

- Home: turn = trim, press = steering/throttle trim, Back = menu, Bind = bind screen.
- Menu: turn = move, press = choose. Throttle is held neutral.
- Serial: `model <1..3>`, `protocol <dumbo|radiolink>` (saved to the active slot).
- Each slot has its own TX ID. Slot 1 keeps the original ID; bind receivers for slots 2 and 3.
