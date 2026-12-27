# DumboRC Protocol Notes

This document describes the over-air format implemented in
[`src/protocol.cpp`](../src/protocol.cpp) and the CC2500 configuration in
[`src/radio.cpp`](../src/radio.cpp).

It is a port of `RadioLink_cc2500.ino` from the
[DIY-Multiprotocol-TX-Module](https://github.com/pascallanger/DIY-Multiprotocol-TX-Module)
(MPM) project. **Cross-check against that file before changing anything here.**
Where this document and the MPM reference disagree, the MPM reference wins
unless the deviation is called out under
[Deviations from MPM](#deviations-from-mpm).

---

## Table of contents

- [Frame timing](#frame-timing)
- [Packet layout](#packet-layout)
- [Channel encoding](#channel-encoding)
- [TX ID and channel replacement](#tx-id-and-channel-replacement)
- [Hop table](#hop-table)
- [PRNG](#prng)
- [Pseudo value](#pseudo-value)
- [Channel selection](#channel-selection)
- [CC2500 configuration](#cc2500-configuration)
- [Worked example](#worked-example)
- [Deviations from MPM](#deviations-from-mpm)
- [Verification checklist](#verification-checklist)

---

## Frame timing

| Parameter | Value | Source |
|---|---|---|
| Frame period | 19,900 µs (≈ 50.25 Hz) | `Protocol::kPeriodUs` |
| Frame length | 34 bytes | `Protocol::kPacketSize` |
| Modulation | MSK / GFSK per CC2500 init block | `kInitRegs` |
| Sync word | `0xBA 0xDC` | `SYNC1`/`SYNC0` |
| Channel change | Per frame | `Protocol::nextChannel()` |

The firmware sends one frame per period. If `loop()` overruns (for example
during a `diag` call, which blocks for ~15 ms), the schedule is resynchronised
rather than firing a burst:

```cpp
if ((int32_t)(micros() - next) > (int32_t)Protocol::kPeriodUs) {
    next = micros() + Protocol::kPeriodUs;   // resync
} else {
    next += Protocol::kPeriodUs;             // normal
}
```

This means the average rate is 50.25 Hz but individual intervals may be
slightly longer after a stall. There are **never** two frames closer than
`kPeriodUs`.

---

## Packet layout

The packet is **34 bytes**, transmitted in order. Offsets are zero-based.

| Offset | Size | Field | Value | Notes |
|---|---|---|---|---|
| 0  | 1  | Length | `33` | Payload bytes after this field |
| 1  | 1  | Header | `0x01` | Bit 0 = telemetry request. `0x01` = no request. |
| 2  | 4  | TX ID | per-board | Little-endian, from ESP32 efuse MAC |
| 6  | 22 | Channels | packed | 16 × 11-bit values, see below |
| 28 | 2  | Pseudo | LE | Per-frame PRNG state |
| 30 | 2  | Reserved | `0x00 0x00` | Always zero in this implementation |
| 32 | 1  | Replaced index | `0..16` | `16` = no replacement |
| 33 | 1  | Checksum | mod 256 | Sum of bytes `1..32` |

### Length

`p[0] = 33` is the number of payload bytes **after** the length field itself
(offsets 1 through 33). Total on-air bytes = 34.

### Header

`p[1] = 0x01` currently means "no telemetry request". If telemetry support is
added later, this byte is where the request bit goes — see the MPM reference
for the exact bit semantics.

### TX ID

Four bytes, little-endian. Derived from the ESP32 efuse MAC:

```cpp
uint32_t seed = (uint32_t)(ESP.getEfuseMac() >> 16);
proto.init(seed);
```

`init()` copies the low 4 bytes of `seed` into `tx_id_`. This is stable across
reflashes of the same board. Two boards with the same MAC will collide — that
is intentional (it matches how the MPM firmware derives its ID).

### Reserved

`p[30]` and `p[31]` are always `0x00`. The MPM reference leaves these as zero
in the base version; if you enable a feature that uses them, update this
section and the checksum range if the byte count changes.

### Checksum

```cpp
uint8_t sum = 0;
for (int i = 1; i <= 32; i++) sum += p[i];
p[33] = sum;
```

The sum covers bytes **1 through 32 inclusive**, mod 256. Byte 0 (length) is
**not** included.

---

## Channel encoding

Sixteen 11-bit channel values are packed little-endian into 22 bytes
(`p[6..27]`). Indices 0–7 carry the live channels; indices 8–15 carry the
failsafe values.

```cpp
uint32_t bits = 0;
int n = 0;
size_t idx = 6;
for (int i = 0; i < 16; i++) {
    uint32_t v = (i < 8) ? channels[i] : kFailsafe[i - 8];
    bits |= v << n;
    n += 11;
    while (n >= 8) {
        p[idx++] = bits & 0xFF;
        bits >>= 8;
        n -= 8;
    }
}
```

After 16 values, `idx` is exactly `6 + 22 = 28`, which is where the pseudo
field begins. The loop terminates cleanly with `bits == 0` and `n < 8`.

### Channel units

| Value | Meaning |
|---|---|
| `170`  | Minimum (full left / full down) |
| `1023` | Midpoint / neutral |
| `1876` | Maximum (full right / full up) |

These constants are `Protocol::kChMin`, `kChMid`, and `kChMax`.

The range `170..1876` is **not** symmetric: the span below midpoint is 853
units, above is 853 units. The `percentToCh` helper in `commands.cpp` maps
`-100..100` onto `kChMid ± (kChMax - kChMid) * pct / 100`, which produces
symmetric endpoints.

### Current channel assignment

The firmware only writes indices 0–2. Indices 3–7 are left at `kChMid`.

| Index | Function | Source |
|---|---|---|
| 0 | Steering | `Inputs::readAxis(inputs.st)` or `percentToCh(cmd_st)` |
| 1 | Throttle | `Inputs::readAxis(inputs.th)` or `percentToCh(cmd_thr)` |
| 2 | Aux | `Inputs::readAxis(inputs.aux)` |
| 3–7 | Unused | `kChMid` (1023) |

**Throttle is forced to `kChMid` when the transmitter is not armed.** See
`updateChannels()` in `src/main.cpp`. Steering and aux pass through
regardless of arming state.

Indices 8–15 are the failsafe block. All eight failsafe values are `kChMid`
in this firmware. If a receiver treats failsafe differently, update
`Protocol::kFailsafe` and rebuild.

---

## TX ID and channel replacement

The four-byte TX ID is derived from the ESP32 efuse MAC:

```cpp
uint32_t seed = (uint32_t)(ESP.getEfuseMac() >> 16);
```

The channel-replacement index is computed from the TX ID:

```cpp
ch_replaced_ = (tx_id_[0] ^ tx_id_[1] ^ tx_id_[2] ^ tx_id_[3]) % 17;
```

The XOR of all four bytes, modulo 17, yields `0..16`.

- Values `0..15` mark an entry in `hop_tab_[0..15]` to replace.
- Value `16` means "no replacement" and refers to `hop_tab_[16]`.

When `ch_replaced_ == 16`, `buildHopTable()` **overwrites slot 16**, which is
the "no replacement" slot itself. This is intentional and matches the MPM
reference. The effect is that `hop_tab_[16]` holds a valid channel
(`12 * 16 + inc`, with the `inc == 9 → 6` adjustment) regardless of whether a
replacement index was chosen.

---

## Hop table

The hop table has **17 entries**:

| Slot | Purpose |
|---|---|
| `hop_tab_[0..15]` | Hopping channels (shuffled) |
| `hop_tab_[16]` | "No replacement" channel, or the replaced slot |

### Construction

```cpp
void Protocol::buildHopTable() {
    uint8_t inc = 3 * (tx_id_[0] & 3);
    for (int i = 0; i < 16; i++) hop_tab_[i] = 12 * i + inc;
    shuffle(tx_id_[0] + (tx_id_[1] << 8));
    shuffle(tx_id_[2] + (tx_id_[3] << 8));
    if (inc == 9) inc = 6;
    hop_tab_[ch_replaced_] = 12 * 16 + inc;
}
```

Step by step:

1. `inc = 3 * (tx_id[0] & 0x03)`. Possible values: `0, 3, 6, 9`.
2. Fill slots 0–15 with `12 * i + inc`. This is a coarse 12-channel stride.
3. Shuffle with seed `tx_id[0] + (tx_id[1] << 8)` (the low 16 bits of the ID).
4. Shuffle again with seed `tx_id[2] + (tx_id[3] << 8)` (the high 16 bits).
5. If `inc == 9`, change it to `6`. This is a protocol fixup in the MPM
   reference — do not remove it.
6. Write `12 * 16 + inc` into `hop_tab_[ch_replaced_]`. Because
   `ch_replaced_` may be 16, this can write into slot 16 (the "no replacement"
   slot) itself.

### Shuffle algorithm

```cpp
void Protocol::shuffle(uint32_t seed) {
    uint32_t id = seed * 0xF65EF9F9UL + 0x2EDDF6CAUL;
    rnd2_ = id;
    for (int i = 0; i < 31; i++) id = prng(id);
    rnd1_ = id;
    for (int i = 0; i < 16; i++) {
        uint8_t r = ((rnd2_ >> 16) + rnd2_ + (rnd1_ >> 16) + rnd1_) & 0x0F;
        rnd2_ = prng(rnd2_);
        rnd1_ = prng(rnd1_);
        uint8_t t = hop_tab_[r];
        hop_tab_[r] = hop_tab_[i];
        hop_tab_[i] = t;
    }
}
```

Notes:

- The shuffle mutates `hop_tab_` **in place**. Calling it twice (as
  `buildHopTable` does) produces a different permutation than calling it once.
- `rnd1_` and `rnd2_` are member state. They are reset at the start of every
  shuffle, so the two shuffles in `buildHopTable` are independent given their
  seeds — the second does not depend on the first's residual state.
- `r` is computed with `& 0x0F` so it is always in `0..15`. The shuffle never
  touches `hop_tab_[16]`.

---

## PRNG

```cpp
uint32_t Protocol::prng(uint32_t r) {
    return 0xA5E2A705UL * r + 0x754DB79BUL;
}
```

A 32-bit linear congruential generator with no modulo. It is used in two
places:

1. The `shuffle()` function, to generate swap indices.
2. Nothing else in this firmware — the per-frame pseudo value uses a different
   recurrence (see below).

The constants `0xA5E2A705` and `0x754DB79B` are taken verbatim from the MPM
reference. They are not standard LCG constants; do not substitute your own.

---

## Pseudo value

`pseudo_` is a 16-bit per-frame value placed at `p[28..29]` little-endian and
also used to index the hop table. It advances once per frame:

```cpp
void Protocol::updatePseudo() {
    pseudo_ = ((pseudo_ * 0xAA) + 0x03) % 0x7673;
}
```

- Multiplier: `0xAA` (170)
- Increment: `0x03` (3)
- Modulus: `0x7673` (30,323)

The modulus keeps `pseudo_` in `0..30322`. The low byte and high byte are
written to `p[28]` and `p[29]` respectively.

### Seeding

`pseudo_` is seeded at init from the TX ID:

```cpp
pseudo_ = tx_id_[0] | (uint32_t(tx_id_[1]) << 8);
```

This is a **deviation from the MPM reference**, where `pseudo` typically
starts at 0 or is seeded per-session. See
[Deviations from MPM](#deviations-from-mpm) for the rationale.

### Update timing

`updatePseudo()` is called **before** the pseudo field is written in
`buildPacket()`:

```cpp
updatePseudo();
p[28] = pseudo_ & 0xFF;
p[29] = pseudo_ >> 8;
```

So the value in the packet is the **post-update** value, not the value used to
pick the channel for that frame. See [Channel selection](#channel-selection)
for the ordering.

---

## Channel selection

`nextChannel()` returns the channel for the **next** frame to transmit:

```cpp
uint8_t Protocol::nextChannel() {
    return hop_tab_[pseudo_ & 0x0F];
}
```

It reads `pseudo_` at the moment it is called. In `main.cpp`, the call order
is:

```cpp
proto.buildPacket(p);                            // updates pseudo_
radio.send(p, sizeof(p), proto.nextChannel());   // reads pseudo_
```

So the channel for frame `N` is `hop_tab_[pseudo_N & 0x0F]`, where `pseudo_N`
is the post-update value that also appears in `p[N][28..29]`.

A receiver that wants to predict or match the hop sequence must:

1. Recover `pseudo_N` from the received packet's bytes 28–29.
2. Compute `hop_tab_[pseudo_N & 0x0F]` using the same hop table construction.

If the receiver knows the TX ID (which it can read from bytes 2–5 of any
received packet), it can reconstruct the entire hop table independently.

---

## CC2500 configuration

### Register init block

The 39-register init block in `src/radio.cpp` (`Radio::kInitRegs`) is copied
**verbatim** from the MPM reference. Do not edit it without cross-checking.

| Address range | Count | Purpose |
|---|---|---|
| `0x00..0x0B` | 12 | IOCFG2..FSCTRL1 (interface, FIFO, frequency synth) |
| `0x0C..0x17` | 12 | FSCTRL0..MCSM1 (frequency offset, modem, main state) |
| `0x18..0x26` | 15 | MCSM0..AGCCTRL1 (main state, AGC, address check) |

Key registers written after the block:

| Address | Name | Value | Purpose |
|---|---|---|---|
| `0x04` | `SYNC1` | `0xBA` | Sync word high byte |
| `0x05` | `SYNC0` | `0xDC` | Sync word low byte |
| `0x0C` | `FSCTRL0` | `FREQ_TUNE` (default `0x00`) | Frequency offset |
| `0x3E` | `PATABLE` | `RF_POWER` (default `0x50`) | Output power |
| `0x0A` | `CHANNR` | per frame | Channel number |

### Sync word

`0xBA 0xDC` is the DumboRC sync word. It is written after the init block
because the block itself programs `0xAB 0xCD` (the CC2500 power-on default for
that pair) — overwriting it is required.

### Frequency tuning

`FSCTRL0` is a signed 8-bit offset in units of ~1.5 kHz (CC2500 datasheet
section 14.1). The firmware exposes this as `freq <n>` with `-127..127`. It is
used during the `sweep` command to hunt for a receiver that is slightly off
frequency.

### Output power

`PATABLE` accepts four values in this firmware:

| Value | Approx. output (CC2500 datasheet) |
|---|---|
| `0x50` | ~-30 dBm before PA |
| `0x97` | ~-16 dBm before PA |
| `0x6E` | ~-8 dBm before PA |
| `0x7F` | ~0 dBm before PA |

With the PA/LNA module, actual output is higher. Start at `0x50` and increase
only after confirming the link works.

### Channel register

`CHANNR` (address `0x0A`) is written per frame with the value from
`nextChannel()`. It is written **before** `STX`, so the PLL settles on the new
channel during the same command sequence.

### Command sequence for one frame

```cpp
strobe(kSidle);                      // IDLE
writeReg(0x0A, channel);             // CHANNR
strobe(kSftx);                       // flush TX FIFO
writeFifo(p, 34);                    // write packet to TX FIFO
strobe(kStx);                        // transmit
```

`STX` triggers the calibration sequence and transmission. The firmware does
**not** wait for `MARCSTATE == 0x13` (TX) or `TXBYTES == 0` before the next
frame; it relies on `SIDLE` at the start of the next frame to abort any
in-flight transmission. If a frame overruns into the next period, the next
`SIDLE` drops it. The `tx_errors` counter in `Runtime` counts frames where
`TXBYTES` was non-zero after `send()` returned, which is a rough proxy for
overruns.

---

## Worked example

Let's trace one frame with concrete values.

### Setup

| Input | Value |
|---|---|
| TX ID | `0xA1 0xB2 0xC3 0xD4` |
| Channels 0–2 | `1023` (steer mid), `1450` (throttle), `1023` (aux) |
| Channels 3–7 | `1023` (unused) |
| Failsafe 0–7 | `1023` |
| Initial `pseudo_` | `0xB2A1` (from `tx_id[0] | tx_id[1] << 8`) |

### Step 1 — `buildPacket`

Header and ID:

```
p[0] = 0x21   // 33
p[1] = 0x01   // no telemetry
p[2] = 0xA1   // tx_id[0]
p[3] = 0xB2   // tx_id[1]
p[4] = 0xC3   // tx_id[2]
p[5] = 0xD4   // tx_id[3]
```

### Step 2 — Channel packing

The first channel value is `1023` (`0x3FF`). Packed little-endian:

- Channel 0 (`0x3FF`) occupies bits 0–10.
- Channel 1 (`1450` = `0x5AA`) occupies bits 11–21.
- Channel 2 (`0x3FF`) occupies bits 22–32.
- ...

The packer writes bytes as soon as 8 bits accumulate. Byte 6 gets bits 0–7 of
channel 0, which is `0xFF`. Byte 7 gets bits 8–10 of channel 0 (`0x3`) in its
low 3 bits, then bits 0–4 of channel 1 (`0x0A` from `0x5AA >> 0`) shifted into
bits 3–7 of the byte.

After all 16 channels, `idx == 28`, exactly one byte past the last channel
byte. The packing is bit-exact; the easiest way to verify your implementation
is to round-trip it: unpack `p[6..27]` into 16 values and compare to the input
array.

### Step 3 — `updatePseudo`

```
pseudo_ = ((0xB2A1 * 0xAA) + 0x03) % 0x7673
```

Compute step by step:

- `0xB2A1 = 45729`
- `45729 * 0xAA = 45729 * 170 = 7,773,930`
- `7,773,930 + 3 = 7,773,933`
- `7,773,933 % 0x7673 (30323) = 7,773,933 - 30323 * 256 = 7,773,933 - 7,762,688 = 11,245`
- `11,245 = 0x2BED`

So:

```
p[28] = 0xED
p[29] = 0x2B
```

### Step 4 — Reserved, replacement, checksum

```
p[30] = 0x00
p[31] = 0x00
p[32] = ch_replaced_   // (0xA1 ^ 0xB2 ^ 0xC3 ^ 0xD4) % 17
```

Compute `ch_replaced_`:

```
0xA1 ^ 0xB2 = 0x13
0x13 ^ 0xC3 = 0xD0
0xD0 ^ 0xD4 = 0x04
0x04 % 17   = 4
```

So `p[32] = 0x04`. This means `hop_tab_[4]` is the replaced channel.

Checksum:

```
sum = p[1] + p[2] + ... + p[32]   (mod 256)
p[33] = sum
```

The exact sum depends on the channel bytes. Verify by recomputing on the
receiver side.

### Step 5 — `nextChannel`

`pseudo_` is now `0x2BED`. Its low nibble is `0xD` (13). So the channel for
this frame is `hop_tab_[13]`.

To compute `hop_tab_[13]`, you need the full shuffle. The seed for the first
shuffle is `tx_id[0] + (tx_id[1] << 8) = 0xA1 + 0xB200 = 0xB2A1`. The second
shuffle uses `tx_id[2] + (tx_id[3] << 8) = 0xC3 + 0xD400 = 0xD4C3`.

Reproducing the shuffle by hand is error-prone — the point of publishing this
example is to give you concrete values to test an implementation against. If
your code produces `p[28..29] = 0xED 0x2B` and `p[32] = 0x04` for the inputs
above, the PRNG and replacement-index paths are correct.

### Step 6 — transmit

`radio.send(p, 34, 0x??)` writes `p` to the TX FIFO and strobes `STX`. The
`0x??` channel is `hop_tab_[13]` from step 5.

---

## Deviations from MPM

These are intentional differences from the MPM reference, documented so a
future maintainer does not "fix" them back:

### Pseudo seeded from TX ID

MPM seeds `pseudo` from 0 or from a per-session counter. This firmware seeds
it from `tx_id[0] | (tx_id[1] << 8)`. Rationale: two transmitters powered on
at the same time with the same channel-0 pseudo value would emit identical
sync headers, which can confuse a receiver that is trying to distinguish them.
Seeding from the ID makes the first frame of each transmitter distinct.

If you observe a receiver that fails to bind or drops frames after this
change, revert to `pseudo_ = 0` in `Protocol::init()` and re-verify.

### Reserved bytes forced to zero

The MPM reference may use `p[30..31]` for optional features in some firmware
variants. This firmware always writes zero.

### No telemetry

`p[1] = 0x01` means "no telemetry request". The firmware never sets the request
bit and never reads telemetry from the CC2500. Adding telemetry is a future
feature; see the `diag` command for a starting point on the RX side.

### No bind mode

The MPM firmware has a bind mode that toggles a specific bit in the packet
header. This firmware does not implement bind. The receiver must already be
bound to the TX ID — which in practice means binding the receiver to a
DumboRC transmitter first, then cloning the TX ID into this firmware, or using
a receiver that binds on power-up regardless of ID.

---

## Verification checklist

Before trusting a change to this protocol implementation, verify:

- [ ] `p[0] == 33` and `p[1] == 0x01`
- [ ] `p[2..5]` matches `proto.txId()`
- [ ] Channel bytes round-trip: unpack `p[6..27]`, compare to input array
- [ ] `p[28..29]` matches the PRNG computation in the worked example
- [ ] `p[32] == (tx_id[0] ^ tx_id[1] ^ tx_id[2] ^ tx_id[3]) % 17`
- [ ] `p[33] == sum(p[1..32]) & 0xFF`
- [ ] `hop_tab_` has 17 entries and `hop_tab_[16]` is non-zero
- [ ] `nextChannel()` returns a value in `0..15` (it indexes the shuffled
      portion only; `hop_tab_[16]` is not used as a hopping channel)
- [ ] One frame per `kPeriodUs` under normal load
- [ ] After a blocking `diag`, the next frame does not fire immediately

For any change that affects the wire format, update this document **and**
[CHANGELOG.md](../CHANGELOG.md) under `## Unreleased`, and say so loudly in the
pull request title.

---

## References

- [DIY-Multiprotocol-TX-Module](https://github.com/pascallanger/DIY-Multiprotocol-TX-Module) —
  `RadioLink_cc2500.ino` is the authoritative source for this protocol
- [CC2500 datasheet](https://www.ti.com/lit/ds/symlink/cc2500.pdf) —
  Texas Instruments, especially sections 14 (frequency synthesizer) and 29
  (register descriptions)
- [CC2500 Errata](https://www.ti.com/lit/er/swrz020/swrz020.pdf) — check before
  reporting radio-side bugs