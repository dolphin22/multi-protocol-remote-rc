# Potentiometer Calibration

This document describes how to calibrate the three optional potentiometer
inputs (steering, throttle, aux) so that the firmware maps them accurately onto
the DumboRC channel range.

Calibration lives in `struct Axis` in [`include/inputs.h`](../include/inputs.h)
and is applied by `Inputs::readAxis` in [`src/inputs.cpp`](../src/inputs.cpp).
The default values are written in `setup()` in [`src/main.cpp`](../src/main.cpp).

If you have not wired the potentiometers yet, read
[WIRING.md](WIRING.md#potentiometers) first.

---

## Table of contents

- [How calibration works](#how-calibration-works)
- [Prerequisites](#prerequisites)
- [The `Axis` struct](#the-axis-struct)
- [Default values](#default-values)
- [Calibration workflow](#calibration-workflow)
- [Reading the live mV output](#reading-the-live-mv-output)
- [Deadband](#deadband)
- [Expo](#expo)
- [Reverse](#reverse)
- [Worked examples](#worked-examples)
- [Verification](#verification)
- [Troubleshooting](#troubleshooting)
- [Limitations](#limitations)
- [Future features](#future-features)
- [References](#references)

---

## How calibration works

Every frame, for each pot, the firmware runs this pipeline:

```
raw ADC
  └─► analogReadMilliVolts()      single sample (mV)
  └─► ×4 average                  Inputs::readAxis
  └─► deadband snap               if |mv − mid_mv| ≤ deadband
  └─► constrain                   clamp to [min_mv, max_mv]
  └─► linear map                  to channel units 170..1876
  └─► expo shaping                float curve around midpoint
  └─► reverse                     mirror around midpoint
  └─► channel value               used by Protocol::channels[]
```

Each stage is a few lines in `Inputs::readAxis`:

```cpp
uint16_t Inputs::readAxis(const Axis& a){
  long mv=0;
  for(int i=0;i<4;i++) mv+=analogReadMilliVolts(a.pin);
  mv/=4;                                       // 1. average 4 samples

  if(a.deadband>0 && abs(mv-a.mid_mv)<=a.deadband) mv=a.mid_mv;  // 2. deadband
  mv=constrain(mv,(long)a.min_mv,(long)a.max_mv);                // 3. constrain

  long span_lo=a.mid_mv-a.min_mv, span_hi=a.max_mv-a.mid_mv;
  uint16_t v;
  if(mv<a.mid_mv) v=map(mv,a.min_mv,a.mid_mv,Protocol::kChMin,Protocol::kChMid);
  else            v=map(mv,a.mid_mv,a.max_mv,Protocol::kChMid,Protocol::kChMax);
                                                                  // 4. linear
  if(a.expo>0.0f){
    float norm=(mv>=a.mid_mv)? float(mv-a.mid_mv)/float(span_hi)
                             : -float(a.mid_mv-mv)/float(span_lo);
    float shaped=(1.0f-a.expo)*norm+a.expo*norm*norm*norm;        // 5. expo
    v=(shaped>=0.0f)
      ? Protocol::kChMid+uint16_t(shaped*(Protocol::kChMax-Protocol::kChMid))
      : Protocol::kChMid-uint16_t(-shaped*(Protocol::kChMid-Protocol::kChMin));
  }
  return a.reverse ? (Protocol::kChMin+Protocol::kChMax-v) : v;   // 6. reverse
}
```

The pipeline is deterministic. The same input mV produces the same channel
value every time, assuming the ADC reading is stable. That makes it possible to
verify an implementation against the [worked examples](#worked-examples).

---

## Prerequisites

Before calibrating, confirm:

- [ ] Potentiometers are wired as described in
      [WIRING.md](WIRING.md#potentiometers): terminal 1 to 3.3 V, terminal 3
      to GND, wiper to the GPIO.
- [ ] The firmware boots and prints `CC2500 PARTNUM=80 VERSION=04` — the
      radio does not need to work for calibration, but the firmware must
      reach `loop()`. See [WIRING.md](WIRING.md#troubleshooting) if it does
      not.
- [ ] You have a serial terminal at **115200 baud**.
- [ ] You can rebuild and reflash the firmware (PlatformIO or Arduino IDE).

Calibration is **not persistent**. It is compiled into the firmware as
constants in `src/main.cpp`. Every time you edit the constants you must rebuild
and reflash. This is a known limitation — see [Future features](#future-features).

---

## The `Axis` struct

Defined in [`include/inputs.h`](../include/inputs.h):

```cpp
struct Axis {
  int   pin       = 0;
  int   min_mv    = 100;
  int   mid_mv    = 1500;
  int   max_mv    = 2900;
  bool  reverse   = false;
  int   deadband  = 0;
  float expo      = 0.0f;
};
```

| Field | Unit | Range | Purpose |
|---|---|---|---|
| `pin` | GPIO | 0..10 | ADC pin (must match `pins::kSt` / `kTh` / `kAux`) |
| `min_mv` | mV | 0..3300 | Reading at mechanical minimum |
| `mid_mv` | mV | 0..3300 | Reading at mechanical center |
| `max_mv` | mV | 0..3300 | Reading at mechanical maximum |
| `reverse` | bool | — | Mirror the output around midpoint |
| `deadband` | mV | 0..500 | Snap readings within `±deadband` of `mid_mv` |
| `expo` | float | 0.0..1.0 | Blend linear and cubic response around midpoint |

### Invariants

- `min_mv < mid_mv < max_mv` — the firmware does not check this. If
  `mid_mv` is not strictly between the two extremes, the linear map in stage 4
  produces garbage. Validate before flashing.
- `deadband` should be less than `min(mid_mv - min_mv, max_mv - mid_mv)` —
  otherwise the entire lower or upper half is dead. In practice, 30–100 mV
  is safe for any sensible pot range.
- `expo = 0.0` disables stage 5 entirely. The float math is skipped.
- `reverse` is applied **after** all other stages. It is a pure mirror around
  the midpoint. It does not invert the input mV.

---

## Default values

The firmware initializes the three axes in `setup()`:

```cpp
inputs.st  = {pins::kSt,  100, 1500, 2900, false, 0, 0.0f};
inputs.th  = {pins::kTh,  100, 1500, 2900, false, 0, 0.0f};
inputs.aux = {pins::kAux, 100, 1500, 2900, false, 0, 0.0f};
```

| Axis | `min_mv` | `mid_mv` | `max_mv` | `reverse` | `deadband` | `expo` |
|---|---|---|---|---|---|---|
| Steering | 100 | 1500 | 2900 | false | 0 | 0.0 |
| Throttle | 100 | 1500 | 2900 | false | 0 | 0.0 |
| Aux      | 100 | 1500 | 2900 | false | 0 | 0.0 |

### Why these defaults

- **100 mV / 2900 mV** — most 10 kΩ pots on a 3.3 V rail do not quite reach
  the rails at their mechanical extremes. A few hundred millivolts of headroom
  at each end is typical because of the pot's end resistance and the ADC's
  nonlinearity near the rails. 100 and 2900 give a symmetric ±1400 mV span
  around the 1500 mV midpoint.
- **1500 mV** — halfway between 100 and 2900, and the expected reading at the
  mechanical center of a pot wired between 3.3 V and GND with a symmetric
  travel.
- **`deadband = 0`** — calibration output is not filtered by default. Once
  calibrated, setting `deadband = 30` (or higher) is recommended for real
  stick use.
- **`expo = 0.0`** — linear response. Expo is an optional shaping feature;
  start linear, add expo only if the stick feel calls for it.
- **`reverse = false`** — the firmware assumes the wiper voltage increases as
  the stick moves from minimum to maximum. If your pot is wired backwards,
  either swap terminals 1 and 3 (physical fix) or set `reverse = true`
  (software fix).

These defaults are good enough to **verify** the wiring, but they are not
calibrated for a specific pot. Real pots have manufacturing tolerance, the
mechanical center is rarely exactly 1500 mV, and the extreme readings vary
from board to board. Calibrate before flying.

---

## Calibration workflow

Calibration is a loop: observe → edit → rebuild → flash → verify. The firmware
does not store calibration at runtime, so every iteration requires a rebuild.

### Step 0 — Prepare

- Confirm the firmware boots and the CC2500 responds.
- Open the serial monitor at **115200 baud**.
- Attach the antenna or a dummy load (the firmware will transmit once it arms).

### Step 1 — Enter pot mode

Type `pot`:

```
> pot
mode=pot
disarmed
```

The firmware switches to pot inputs and **disarms**. The live mV output starts
printing every 500 ms:

```
mV st=1512 th=1503 aux=1506
mV st=1511 th=1504 aux=1505
mV st=1513 th=1503 aux=1507
```

If you do not see this output, you are not in pot mode. Type `pot` again.

### Step 2 — Observe each axis

For each pot, move the stick slowly through its full range and note the
readings:

| Position | Steering (mV) | Throttle (mV) | Aux (mV) |
|---|---|---|---|
| Full left / down / low | _note_ | _note_ | _note_ |
| Center | _note_ | _note_ | _note_ |
| Full right / up / high | _note_ | _note_ | _note_ |

Hold each position for at least **1 second** so the print samples the steady
state. Take the median of 2–3 printed values per position — the print is a
single-sample reading and can be ±10 mV noisy.

### Step 3 — Choose `min_mv`, `mid_mv`, `max_mv`

Use the observed values, then pad by ~5% to avoid clamping at the extremes:

- **`min_mv`** — observed minimum, rounded down by 20–50 mV
- **`mid_mv`** — observed center, **exactly as measured** (do not round to
  1500)
- **`max_mv`** — observed maximum, rounded up by 20–50 mV

The padding at `min_mv` and `max_mv` ensures the firmware reaches `kChMin` and
`kChMax` at full mechanical travel rather than clamping just short. The
midpoint must be exact — rounding it shifts neutral and can prevent arming
(see [Troubleshooting](#arming-never-succeeds)).

### Step 4 — Edit `src/main.cpp`

Update the three `inputs.*` initializations in `setup()`:

```cpp
inputs.st  = {pins::kSt,  120, 1498, 2880, false, 0, 0.0f};
inputs.th  = {pins::kTh,  130, 1503, 2890, false, 0, 0.0f};
inputs.aux = {pins::kAux, 110, 1501, 2900, false, 0, 0.0f};
```

### Step 5 — Rebuild and reflash

```bash
pio run -t upload
```

Or use the Arduino IDE's upload button.

### Step 6 — Verify

After flashing, the firmware **boots into serial mode**, not pot mode. Repeat:

```
> pot
mode=pot
disarmed
```

Watch the `mV` output and confirm it matches your expected values at each
stick position. Then test the channel mapping by sending `status` while moving
the throttle:

```
> status
state=DISARMED mode=pot freq=0 power=50 limit=30 thr=0 st=0 frames=45 errors=0
```

`thr` is the mapped throttle channel value (not mV). At mechanical center it
should be near 1023. At full travel it should be near 1876.

### Step 7 — Arm

With the throttle at mechanical center:

```
> arm
arming: throttle neutral
```

Hold the stick neutral for 3 seconds. You should see:

```
ARMED
```

If you do not, the calibration is off — the mapped throttle at mechanical
center is not within ±40 of `kChMid` (1023). See
[Troubleshooting](#arming-never-succeeds).

### Step 8 — Add deadband and expo (optional)

Once the raw mapping works, add deadband to remove center jitter:

```cpp
inputs.st  = {pins::kSt,  120, 1498, 2880, false, 30, 0.0f};
inputs.th  = {pins::kTh,  130, 1503, 2890, false, 30, 0.0f};
inputs.aux = {pins::kAux, 110, 1501, 2900, false, 30, 0.0f};
```

Then, if the stick feel is too sharp near center, add expo:

```cpp
inputs.st  = {pins::kSt,  120, 1498, 2880, false, 30, 0.25f};
```

Rebuild, reflash, and repeat step 6 to verify.

---

## Reading the live mV output

The calibration print is in `loop()` in [`src/main.cpp`](../src/main.cpp):

```cpp
if(rt.use_pots && millis()-last_cal_print>cfg::kCalPrintMs){
    last_cal_print=millis();
    Serial.printf("mV st=%u th=%u aux=%u\n",
      (unsigned)analogReadMilliVolts(pins::kSt),
      (unsigned)analogReadMilliVolts(pins::kTh),
      (unsigned)analogReadMilliVolts(pins::kAux));
}
```

Key facts:

- **Only prints in pot mode.** `rt.use_pots` must be true. Send `pot` first.
- **Single sample per axis per print.** Each `analogReadMilliVolts` call is
  one reading, not the 4-sample average that `Inputs::readAxis` uses. The
  printed value is noisier than the value that actually feeds the channel.
- **500 ms interval.** `cfg::kCalPrintMs = 500`. Hold each position for at
  least 1 second to see multiple samples.
- **Uses `pins::kSt` / `kTh` / `kAux` directly**, not `inputs.st.pin` etc. If
  you change a pin in `config.h`, the print updates automatically. If you
  change only `inputs.st.pin` without changing `pins::kSt`, the print will
  show the wrong pin's reading. Keep them in sync.

### Why the print is single-sample

`analogReadMilliVolts` on the ESP32-C3 uses the factory ADC calibration from
the efuse to convert raw counts to millivolts. A single reading is accurate to
within ±10 mV in the middle of the range but can be ±50 mV near the rails
(below ~200 mV or above ~3100 mV). Averaging 4 samples (as `readAxis` does)
reduces the noise but does not correct the nonlinearity.

For calibration purposes, single-sample readings are fine if you take the
median of several values. Do not trust a single printed number — watch the
output for 2–3 seconds and use the stable value.

### Using the printed values in a script

If you want to automate calibration, you can parse the serial output:

```bash
# Capture 5 seconds of readings to a file
timeout 5 cat /dev/ttyACM0 | grep '^mV ' > cal.log
```

Then compute the min, median, and max of each column in a spreadsheet or
script. This is more accurate than eyeballing it, especially for the midpoint
where the mechanical center is hard to find by feel.

---

## Deadband

`deadband` is a millivolt window around `mid_mv`. Readings inside the window
snap to exact `mid_mv` before the linear map runs.

```cpp
if(a.deadband>0 && abs(mv-a.mid_mv)<=a.deadband) mv=a.mid_mv;
```

### Effect

With `deadband = 30` and `mid_mv = 1500`:

| Raw mV | After deadband | Channel (linear, `min=100, max=2900`) |
|---|---|---|
| 1450 | 1450 | 843 |
| 1470 | 1500 | 1023 |
| 1500 | 1500 | 1023 |
| 1530 | 1500 | 1023 |
| 1531 | 1531 | 1042 |

The deadband removes jitter in the center. Without it, ADC noise at the
mechanical center causes the channel value to wobble by ±20 units, which
shows up as a visible jitter on the receiver's servo or motor.

### When to use it

- **Always**, for real stick use. 30 mV is a good starting point for most
  pots.
- **Increase** to 50–80 mV if the pot is noisy (long wires, worn pot, or
  noisy power rail).
- **Decrease** to 10–20 mV if you need very fine control near center (e.g.
  for a steering axis on a car with tight alignment).
- **Set to 0** only for calibration observation, never for flight.

### Edge discontinuity

The deadband creates a **jump** at its edge. With `deadband = 30` and the
defaults:

- At `mv = 1530`: `mv` is within 30 of 1500, so it snaps to 1500, and the map
  produces `1023`.
- At `mv = 1531`: `mv` is outside the deadband, so it maps as-is:
  `map(1531, 1500, 2900, 1023, 1876) = 1042`.

So a 1 mV change at the deadband edge causes a **19-unit jump** in the channel
value. This is visible on an oscilloscope and is sometimes noticeable to a
pilot as a small "bump" when leaving neutral.

The firmware does not smooth the deadband transition. If the bump is
objectionable:

- Increase `deadband` to move the edge further from where the pilot operates.
- Or accept it — the jump is small and rarely problematic in practice.

A smooth transition would require a different algorithm (e.g. linear ramp
from `mid_mv - deadband` to `mid_mv - deadband/2`, then flat from
`mid_mv - deadband/2` to `mid_mv + deadband/2`). This is not implemented; see
[Future features](#future-features).

### Deadband and arming

The deadband also affects arming in pot mode. See
[Calibration and arming](#calibration-and-arming) below.

---

## Expo

`expo` is a float in `0.0..1.0` that blends a linear response with a cubic
response around the midpoint.

```cpp
float norm=(mv>=a.mid_mv)? float(mv-a.mid_mv)/float(span_hi)
                         : -float(a.mid_mv-mv)/float(span_lo);
float shaped=(1.0f-a.expo)*norm+a.expo*norm*norm*norm;
```

### Effect

`norm` is the normalized position: `-1.0` at `min_mv`, `0.0` at `mid_mv`,
`+1.0` at `max_mv`. `shaped` is the blend:

```
shaped = (1 - expo) * norm + expo * norm³
```

| `expo` | At 25% stick | At 50% stick | At 75% stick | Feel |
|---|---|---|---|---|
| 0.0 | 0.250 | 0.500 | 0.750 | Linear |
| 0.3 | 0.191 | 0.390 | 0.629 | Mild softening |
| 0.6 | 0.126 | 0.275 | 0.506 | Significant softening |
| 1.0 | 0.016 | 0.125 | 0.422 | Full cubic |

(Percentages are normalized from midpoint: 50% = halfway from center to max.)

Expo reduces the response near center and increases it near the extremes. The
result is finer control near neutral without losing full travel.

### When to use it

- **Steering** — expo `0.2..0.4` is common. Most car and boat pilots prefer
  softer steering near center.
- **Throttle** — usually `0.0` (linear). Expo on throttle can make throttle
  response unpredictable; leave it linear unless you have a specific reason.
- **Aux** — usually `0.0`. Aux is typically a switch or mode channel, not a
  proportional control.

### Interaction with deadband

Expo is applied **after** the linear map, which is applied **after** the
deadband. So the order is:

1. Deadband snaps `mv` to `mid_mv` if within window.
2. Linear map produces a channel value in `170..1876`.
3. Expo modifies the channel value around `kChMid` (1023).

This means the deadband and expo operate on different quantities (mV vs channel
units) and do not interact directly. Setting `deadband = 30` and `expo = 0.5`
gives a response that is flat within ±30 mV of center, then curved outward
from there.

### Interaction with reverse

Expo is applied **before** reverse. So the response curve is curved first,
then mirrored. This is the intuitive order: expo shapes the stick response,
reverse flips the direction. Reversing first, then applying expo, would
produce a different curve (the expo would soften the wrong side).

---

## Reverse

`reverse` mirrors the channel value around the midpoint:

```cpp
return a.reverse ? (Protocol::kChMin+Protocol::kChMax-v) : v;
```

Since `kChMin + kChMax = 170 + 1876 = 2046 = 2 × 1023 = 2 × kChMid`, the
mirror is exact and preserves the midpoint:

| Input `v` | `kChMin + kChMax - v` |
|---|---|
| 170 (min) | 1876 (max) |
| 1023 (mid) | 1023 (mid) |
| 1876 (max) | 170 (min) |
| 1384 | 662 |

Reverse is applied **after** all other stages, including expo. It is a pure
output transform.

### When to use it

- The pot is physically wired backwards (terminal 1 and 3 swapped).
- The stick direction feels wrong for the pilot.
- A particular model requires an inverted channel.

If the pot is wired backwards, **prefer fixing the wiring** (swap terminals 1
and 3) over setting `reverse = true`. Wiring fixes are visible in the build
and cannot be forgotten; a `reverse` flag buried in `src/main.cpp` is easy to
overlook when copying calibration between boards.

Use `reverse = true` only when the wiring cannot be changed (e.g. a
commercial stick assembly with inaccessible wiring).

### Reverse and arming

Reverse does not affect arming. The arming check compares the throttle channel
value to `kChMid` with a ±40 band; reverse preserves the midpoint, so the
check behaves the same with or without reverse.

---

## Worked examples

These examples let you verify an implementation against the firmware without
hardware. Each shows the full pipeline from raw mV to final channel value.

### Test fixture

Use this `Axis` config for all examples:

```cpp
Axis test{pin, 200, 1500, 2800, false, 30, 0.3f};
//       pin, min, mid, max, rev, deadband, expo
```

So `min_mv = 200`, `mid_mv = 1500`, `max_mv = 2800`, `deadband = 30`,
`expo = 0.3`, `reverse = false`.

`span_lo = 1500 - 200 = 1300`, `span_hi = 2800 - 1500 = 1300`.
`kChMin = 170`, `kChMid = 1023`, `kChMax = 1876`.

### Example 1 — 2200 mV (above midpoint, outside deadband)

| Stage | Calculation | Result |
|---|---|---|
| Raw mV (averaged) | — | 2200 |
| Deadband | `|2200 - 1500| = 700 > 30` → no snap | 2200 |
| Constrain | `2200 ∈ [200, 2800]` → no change | 2200 |
| Linear map | `2200 ≥ 1500` → `map(2200, 1500, 2800, 1023, 1876)` | 1482 |
| | `= (2200-1500) × 853 / 1300 + 1023` | |
| | `= 700 × 853 / 1300 + 1023` | |
| | `= 459 + 1023` | |
| Expo | `norm = (2200-1500) / 1300 = 0.5385` | |
| | `norm³ = 0.1562` | |
| | `shaped = 0.7 × 0.5385 + 0.3 × 0.1562` | |
| | `shaped = 0.3770 + 0.0469 = 0.4238` | |
| | `v = 1023 + uint16_t(0.4238 × 853)` | |
| | `v = 1023 + uint16_t(361.5) = 1023 + 361` | **1384** |
| Reverse | `false` → no change | **1384** |

**Final channel: 1384.** Compare to the linear value of 1482 — expo reduced
the response by ~98 channel units (about 100/1706 ≈ 5.7% of full scale).

### Example 2 — 1480 mV (within deadband)

| Stage | Calculation | Result |
|---|---|---|
| Raw mV (averaged) | — | 1480 |
| Deadband | `|1480 - 1500| = 20 ≤ 30` → snap to 1500 | 1500 |
| Constrain | `1500 ∈ [200, 2800]` → no change | 1500 |
| Linear map | `1500 ≥ 1500` → `map(1500, 1500, 2800, 1023, 1876)` | 1023 |
| | `= 0 × 853 / 1300 + 1023 = 1023` | |
| Expo | `norm = (1500-1500) / 1300 = 0` | |
| | `shaped = 0` | |
| | `v = 1023 + 0` | **1023** |
| Reverse | `false` → no change | **1023** |

**Final channel: 1023** (exact midpoint).

### Example 3 — 500 mV (below midpoint, outside deadband)

| Stage | Calculation | Result |
|---|---|---|
| Raw mV (averaged) | — | 500 |
| Deadband | `|500 - 1500| = 1000 > 30` → no snap | 500 |
| Constrain | `500 ∈ [200, 2800]` → no change | 500 |
| Linear map | `500 < 1500` → `map(500, 200, 1500, 170, 1023)` | 366 |
| | `= (500-200) × 853 / 1300 + 170` | |
| | `= 300 × 853 / 1300 + 170` | |
| | `= 196 + 170` | |
| Expo | `norm = -(1500-500) / 1300 = -0.7692` | |
| | `norm³ = -0.4552` | |
| | `shaped = 0.7 × (-0.7692) + 0.3 × (-0.4552)` | |
| | `shaped = -0.5384 - 0.1366 = -0.6750` | |
| | `shaped < 0` → `v = 1023 - uint16_t(0.6750 × 853)` | |
| | `v = 1023 - uint16_t(575.8) = 1023 - 575` | **448** |
| Reverse | `false` → no change | **448** |

**Final channel: 448.** Compare to the linear value of 366 — expo softened
the deviation from midpoint from 657 to 575 units.

### Example 4 — Same as example 1, with `reverse = true`

| Stage | Result |
|---|---|
| Everything through expo | 1384 |
| Reverse | `170 + 1876 - 1384 = 2046 - 1384` |
| **Final channel** | **662** |

Mirror check: `1023 - 1384 = -361`, `1023 + 361 = 1384`, so 1384 is 361 units
above midpoint. The mirror is `1023 - 361 = 662`, which is 361 units below
midpoint. Exact.

### Example 5 — Clamping at the low end

With `min_mv = 200`, a reading of 100 mV clamps:

| Stage | Calculation | Result |
|---|---|---|
| Raw mV | — | 100 |
| Deadband | `|100 - 1500| = 1400 > 30` → no snap | 100 |
| Constrain | `100 < 200` → clamp to 200 | 200 |
| Linear map | `map(200, 200, 1500, 170, 1023)` | 170 |
| Expo | `norm = -(1500-200)/1300 = -1.0` | |
| | `shaped = 0.7 × (-1.0) + 0.3 × (-1.0) = -1.0` | |
| | `v = 1023 - uint16_t(853) = 170` | **170** |
| Reverse | `false` → 170 | **170** |

**Final channel: 170** (`kChMin`).

### Example 6 — Clamping at the high end

With `max_mv = 2800`, a reading of 3200 mV clamps:

| Stage | Calculation | Result |
|---|---|---|
| Raw mV | — | 3200 |
| Deadband | `|3200 - 1500| = 1700 > 30` → no snap | 3200 |
| Constrain | `3200 > 2800` → clamp to 2800 | 2800 |
| Linear map | `map(2800, 1500, 2800, 1023, 1876)` | 1876 |
| Expo | `norm = (2800-1500)/1300 = 1.0` | |
| | `shaped = 0.7 × 1.0 + 0.3 × 1.0 = 1.0` | |
| | `v = 1023 + uint16_t(853) = 1876` | **1876** |
| Reverse | `false` → 1876 | **1876** |

**Final channel: 1876** (`kChMax`).

---

## Verification

Before trusting a calibration, verify these properties:

### Round-trip check

For a known `Axis` config and input `mv`, the output should match the worked
examples above. If your implementation produces different numbers, the
pipeline is wrong.

| Input mV | Expected channel (fixture above) |
|---|---|
| 100 | 170 |
| 200 | 170 |
| 500 | 448 |
| 1480 | 1023 |
| 1500 | 1023 |
| 1530 | 1023 |
| 1531 | 1042 |
| 2200 | 1384 |
| 2800 | 1876 |
| 3200 | 1876 |

If your values differ, check:

- **Deadband boundary** — is the comparison `<=` or `<`? The code uses `<=`,
  so `1530` snaps but `1531` does not.
- **Expo sign** — negative `norm` should produce negative `shaped`, then
  subtract from `kChMid`.
- **Integer truncation** — `uint16_t()` truncates toward zero, not rounds.
- **Map direction** — `map` with `in_min > in_max` is undefined; make sure
  `mid_mv` is between `min_mv` and `max_mv`.

### Calibration and arming

The arming check in pot mode is in `ArmState::update`
([`src/arm.cpp`](../src/arm.cpp)):

```cpp
constexpr uint16_t kNeutralBand = 40;
bool neutral=(abs((int)throttle_ch-(int)Protocol::kChMid)<=kNeutralBand);
if(pot_mode && !neutral){
    arm_start_=millis();
    return;
}
```

So arming requires the **mapped** throttle channel value to be within ±40 of
`kChMid` (1023) at the moment the arming sequence runs. If the mechanical
center does not map to within ±40 of 1023, arming will never complete.

How accurate must `mid_mv` be? Solve for the mV tolerance:

```
40 channel units × (max_mv - mid_mv) / 853 = mV tolerance
```

With the default span of 1400 mV: `40 × 1400 / 853 = 65.6 mV`.

So the mechanical center must read within **±65 mV of `mid_mv`** for arming
to succeed. If the pot jitters by ±50 mV at center, arming will be
intermittent. The fix is to add deadband:

With `deadband = 60`, readings within ±60 mV of `mid_mv` snap to `mid_mv`,
which maps to exactly 1023. That guarantees arming whenever the physical
center is within ±60 mV of the calibrated midpoint.

**In practice, set `deadband` to at least as large as the observed noise at
center.** If the pot prints `1498 ± 40 mV` at center, set `deadband = 50` to
ensure arming succeeds reliably.

### Full-travel check

Move each stick to its mechanical extremes and confirm:

- Steering full left → `st` in `status` reads ~170
- Steering full right → `st` reads ~1876
- Throttle full down → `thr` reads ~170
- Throttle full up → `thr` reads ~1876

If the value clamps short of 170 or 1876, `min_mv` is too high or `max_mv`
too low. If the value exceeds 170 or 1876 (unlikely — the map clamps), check
the `Axis` config.

### Center check

At mechanical center, confirm:

- `st` reads ~1023 (within ±40)
- `thr` reads ~1023 (within ±40) — required for arming
- `aux` reads ~1023 (or whatever you set `mid_mv` to)

If the center reading is off by more than ±40, adjust `mid_mv` and reflash.

---

## Troubleshooting

### No `mV` output

- **Not in pot mode.** Send `pot`. The print only runs when `rt.use_pots` is
  true.
- **Serial monitor not open** or at the wrong baud rate. Must be 115200.
- **USB CDC not enumerated.** Check `ls /dev/ttyACM*` (Linux) or Device
  Manager (Windows). Reconnect the USB cable.

### `mV` values are stuck at 0 or 4095

- **Pot not wired.** Check terminal 1 to 3.3 V, terminal 3 to GND, wiper to
  the GPIO.
- **Wrong GPIO in `config.h`.** Check `pins::kSt`, `pins::kTh`, `pins::kAux`
  match your wiring.
- **GPIO not an ADC pin.** The ESP32-C3 ADC pins are GPIO 0–4. Pins 5 and
  above are not ADC-capable. If you wired a pot to GPIO 5, it will not read.

### `mV` values are noisy (±50 mV or more)

- **Wire length.** Keep pot wires under 20 cm.
- **Shared ground.** Route all three pot grounds to a single point on the
  ESP32 GND pin, not daisy-chained through the CC2500's ground.
- **Decoupling.** Add 100 nF from each wiper to GND at the ESP32 end.
- **Power supply noise.** The PA draws current spikes during TX; if the 3.3 V
  rail is not decoupled, it can couple noise into the ADC. Add a 10 µF bulk
  capacitor near the ESP32's 3.3 V pin.
- **Bad pot.** Worn pots are noisy. Replace with a known-good pot.

If the noise cannot be eliminated, increase `deadband` to swallow it. A
deadband of 60–100 mV is acceptable for most sticks.

### Arming never succeeds

The throttle at mechanical center does not map to within ±40 of 1023. See
[Calibration and arming](#calibration-and-arming) for the full analysis.

Quick fixes:

1. Re-measure the center mV and set `mid_mv` to the **actual** measured value,
   not a rounded 1500.
2. Add `deadband = 60` (or higher) to swallow center noise.
3. Verify `reverse` is not set on the throttle axis unless you intended it —
   reverse preserves the midpoint, but a miscalibrated reversed axis is harder
   to diagnose.

### Full travel does not reach 170 or 1876

- **`min_mv` too high.** Lower it (allow more headroom at the low end).
- **`max_mv` too low.** Raise it.
- **Pot mechanical range is smaller than expected.** Some pots only sweep
  2800 mV, not 3300. Measure the actual range and set `min_mv` / `max_mv`
  accordingly.

### `status` shows `st` or `thr` oscillating near 1023

This is center jitter. Add `deadband`. See [Deadband](#deadband).

### Reverse does not work

- **Check the field order.** `reverse` is the 5th field in the aggregate
  initializer: `{pin, min, mid, max, reverse, deadband, expo}`. If you inserted
  a value in the wrong position, the firmware interprets it as `deadband` or
  `expo` instead of `reverse`.
- **Rebuild and reflash.** Editing `src/main.cpp` does not take effect until
  you upload.

### Calibration seems to reset after every boot

It does not reset — the calibration is compiled into the firmware. What
resets is the **input mode**: `use_pots` starts `false` (serial mode) after
every boot. Send `pot` to switch to pot mode. The `Axis` values persist
because they are constants in flash.

### `mV` print shows different pins than `status` uses

The print reads `pins::kSt` / `kTh` / `kAux` directly. The channel values come
from `inputs.st.pin` / `th.pin` / `aux.pin`. If you changed one without the
other, they diverge. Keep them in sync by changing only `config.h` and letting
`setup()` initialize `inputs.*` from `pins::*`.

---

## Limitations

### Not persistent

Calibration is compiled into the firmware. Editing `Axis` values requires a
rebuild and reflash. There is no NVS storage, no serial command to update
`mid_mv` at runtime, and no way to save calibration between firmwares.

If you maintain multiple models with different calibration, you must keep
multiple copies of `src/main.cpp` or use `git` branches. See
[Future features](#future-features) for the planned fix.

### No sub-trim

The firmware assumes `mid_mv` is the exact mechanical center. If a stick is
mechanically offset (e.g. a flight mode switch biases the stick), there is no
way to trim the output without physically adjusting the pot or editing
`mid_mv`. Sub-trim is a planned feature.

### No dual-rate

There is no way to scale a channel's response (e.g. 70% rates for a beginner
mode). The `expo` field changes the shape but not the endpoints; the `reverse`
field flips direction. Dual-rate is a planned feature.

### No per-channel `limit`

The `thr_limit` in `Runtime` only applies to serial throttle (`t` commands).
In pot mode, `thr_limit` is ignored. Throttle authority comes purely from the
pot's range and the `min_mv` / `max_mv` calibration. A per-axis rate limit is
a planned feature.

### No deadband smoothing

As noted in [Deadband](#deadband), the deadband edge is a hard discontinuity.
A smooth ramp from `mid_mv - deadband` to `mid_mv` would be more pleasant but
is not implemented.

### No auto-calibration

There is no `cal st` command to record min/mid/max over a 5-second window.
Calibration is manual: watch the print, note the values, edit the source,
rebuild, reflash. A `cal` command that writes to NVS is a planned feature.

---

## Future features

These are natural extensions that would improve calibration significantly. They
are not implemented in the current firmware.

### NVS persistence

Store the three `Axis` configs in the ESP32's NVS (via `Preferences` or the
`nvs_flash` API). Add a `cal` command that accepts `min/mid/max` and writes
them to NVS. On boot, `setup()` loads from NVS if present, falling back to
the compiled defaults.

### Runtime sub-trim

Add a `subtrim <axis> <mv>` command that adds a per-axis offset to the
mapped output:

```cpp
struct Axis {
  // ...existing fields...
  int subtrim = 0;  // channel units, applied after map
};
```

This lets pilots trim a stick without reflashing.

### Dual-rate

Add a `rate <axis> <percent>` command that scales the channel response around
the midpoint:

```cpp
// After map, before expo:
long delta = v - kChMid;
delta = delta * rate_percent / 100;
v = kChMid + delta;
```

A `rate 70` command would apply 70% rates. A second `rate` slot per axis could
enable a switch between two rates.

### Custom expo curves

The single-parameter expo curve is a cubic blend. Multi-point curves (e.g.
three-point or five-point piecewise linear) are more flexible for racing but
require more storage and a different configuration UI. Low priority.

### Auto-calibrate command

A `cal st` command that, over a 5-second window, tracks the min, median, and
max mV for the steering axis and prints the results. This would eliminate the
manual "hold at each position for 1 second" step. The command would not write
to NVS by itself, but would print values that the user can copy into the
source (or, with NVS persistence, into a `cal` command directly).

### Per-channel `limit` in pot mode

Apply `thr_limit` to the mapped throttle in pot mode as a safety cap. This
would limit throttle authority even if the pot is moved to full travel. Useful
for bench testing and for pilots who want to limit top speed without
recalibrating.

### Deadband smoothing

Replace the hard deadband with a linear ramp:

```
mv ≤ mid - deadband:       map normally
mid - deadband < mv < mid: linear ramp from edge to 1023
mv ≥ mid + deadband:       map normally
```

This removes the edge discontinuity at the cost of slightly more complex code.

---

## References

- [`include/inputs.h`](../include/inputs.h) — `Axis` struct definition
- [`src/inputs.cpp`](../src/inputs.cpp) — `Inputs::readAxis` implementation
- [`src/main.cpp`](../src/main.cpp) — `inputs.*` initialization and
  calibration print
- [`include/config.h`](../include/config.h) — pin assignments and
  `cfg::kCalPrintMs`
- [`src/arm.cpp`](../src/arm.cpp) — `ArmState::update` arming check
- [WIRING.md](WIRING.md) — physical pot wiring
- [COMMANDS.md](COMMANDS.md) — `pot`, `serial`, `arm`, `status` commands
- [ESP32-C3 ADC documentation](https://docs.espressif.com/projects/esp-idf/en/latest/esp32c3/api-reference/peripherals/adc.html) —
  ADC characteristics and `analogReadMilliVolts` calibration