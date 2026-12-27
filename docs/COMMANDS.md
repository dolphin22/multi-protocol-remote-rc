# Serial Command Reference

The firmware exposes a line-based command interface on the USB CDC serial
port. This document describes every command, its arguments, its behavior, and
its response format.

The implementation is in [`src/commands.cpp`](../src/commands.cpp). The
command table is `kCmds[]`; the parser is `handleLine`. The non-blocking line
reader is `readSerial`.

---

## Table of contents

- [Serial interface](#serial-interface)
- [Command parsing rules](#command-parsing-rules)
- [Runtime state](#runtime-state)
- [Command summary](#command-summary)
- [Input mode commands](#input-mode-commands)
- [Arming commands](#arming-commands)
- [Throttle and steering commands](#throttle-and-steering-commands)
- [Status and diagnostic commands](#status-and-diagnostic-commands)
- [RF tuning commands](#rf-tuning-commands)
- [Meta commands](#meta-commands)
- [Response formats](#response-formats)
- [Error messages](#error-messages)
- [Safety and side effects](#safety-and-side-effects)
- [Automation examples](#automation-examples)
- [Troubleshooting](#troubleshooting)
- [Extending the command table](#extending-the-command-table)
- [References](#references)

---

## Serial interface

### Port parameters

| Setting | Value |
|---|---|
| Baud rate | 115200 |
| Data bits | 8 |
| Parity | None |
| Stop bits | 1 |
| Flow control | None |
| Line terminator | `\n` or `\r` (both accepted) |
| Character encoding | ASCII |

The firmware calls `Serial.begin(115200)` in `setup()`. On ESP32-C3 with
`ARDUINO_USB_CDC_ON_BOOT=1`, the serial port is the USB CDC device, not the
UART0 pins. No external USB-to-UART adapter is needed.

### Boot delay

There is a 1500 ms delay in `setup()` before the firmware starts:

```cpp
Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(0);
#endif
delay(1500);
```

This gives the host time to enumerate the USB device and open the port. On
some hosts the port appears before the delay ends; on others it appears during
the delay. If you miss the boot banner, reconnect the serial monitor — the
firmware does not reprint it.

### `setTxTimeoutMs(0)`

On ESP32-C3, the default CDC TX timeout is 50 ms. If the host stops reading
(closes the port, disconnects, or hangs), writes block for 50 ms each, which
stalls the RF loop. `Serial.setTxTimeoutMs(0)` makes writes non-blocking:
they return immediately if the host is not reading, and the bytes are dropped.

This is why the firmware keeps transmitting even when no serial host is
connected. It also means log messages sent while the host is disconnected
are lost, not buffered. If you reconnect, you see only new output.

### Line termination

The reader accepts both `\n` (LF) and `\r` (CR) as line terminators:

```cpp
if (c == '\n' || c == '\r') {
    buf[len] = '\0';
    if (!overflow) handleLine(rt, buf);
    else           Serial.println("line too long");
    len = 0; overflow = false;
}
```

A `\r\n` sequence produces an **empty line** (the `\r` ends the command, the
`\n` ends the empty line). Empty lines are silently ignored by `handleLine`
because `strtok` returns `nullptr`. This means sending `t 25\r\n` produces one
command execution and one no-op. No error, no extra output.

### Buffer size

The line buffer is 64 bytes (`cfg::kSerialBuf`). Lines longer than 63
characters (plus the terminator) trigger `line too long` and are discarded:

```cpp
} else if (len < sizeof(buf) - 1) {
    buf[len++] = c;
} else {
    overflow = true;
}
```

The overflow flag persists until the terminator, so a long line does not
execute as a truncated command. It is dropped entirely.

### Drain limit

`readSerial` reads at most 64 bytes per call (`cfg::kSerialDrain`):

```cpp
for (int n = 0; n < cfg::kSerialDrain && Serial.available() > 0; n++) {
    char c = Serial.read();
    ...
}
```

This is called from `loop()` once per frame (~50 Hz). At 115200 baud, the
serial port can deliver ~11520 bytes/second. The firmware reads at most
64 × 50 = 3200 bytes/second from `readSerial`, which is slower than the wire
rate.

**Consequence:** if you paste a large block of commands (e.g. 10 commands
back-to-back) into the terminal, the firmware will process them over several
frames, and the serial RX buffer (typically 256 bytes on ESP32) may overflow,
dropping characters. Send commands one at a time, or add a small delay between
them.

For automation, see [Automation examples](#automation-examples).

---

## Command parsing rules

### Tokenization

The parser uses `strtok` with a space delimiter:

```cpp
char* cmd=strtok(line," ");
if(!cmd) return;
char* arg=strtok(nullptr," ");
```

- **Command** = first token (up to first space).
- **Argument** = second token (up to next space or end).
- **Additional tokens** are ignored.

This means:

| Input | Command | Argument | Behavior |
|---|---|---|---|
| `arm` | `arm` | none | Executes |
| `arm now please` | `arm` | `now` | Ignores `now`, executes `arm` |
| `t 25` | `t` | `25` | Executes with arg `25` |
| `t 25 extra` | `t` | `25` | Executes with arg `25`, ignores `extra` |
| `  arm` | `arm` | none | Leading spaces are skipped by `strtok` |
| `t  25` | `t` | `25` | Multiple spaces are skipped |
| `` (empty) | none | — | Silent no-op |

### Numeric arguments

Numeric arguments are parsed with `strtol`:

```cpp
long v = arg ? strtol(arg, &end, 10) : 0;
bool num = arg && end != arg && *end == '\0';
```

- **Base 10** — `strtol(arg, &end, 10)`. Hex values like `0x50` are **not**
  parsed by this path. Use `power 50` (no `0x`), not `power 0x50`.
- **Full consumption** — `*end == '\0'` checks that the entire argument was
  numeric. `t 25abc` fails `num` and triggers the "missing argument" error.
- **Leading whitespace** — `strtol` skips leading whitespace inside the
  argument. `t  25` works.
- **Sign** — `strtol` accepts a leading `-` or `+`. `t -50` and `t +50` both
  work.
- **Empty argument** — if no argument is given, `arg` is `nullptr` and `num`
  is `false`. Command handlers see `has_num = false`.

### The `power` exception

`power` does **not** use the numeric parser. It reads the raw argument as hex:

```cpp
void cmdPower(Runtime& rt, const char *arg, bool, long) {
  if(!arg){ Serial.println("power <50|97|6E|7F>"); return; }
  uint8_t pw=(uint8_t)strtol(arg,nullptr,16);
  if(!rt.radio->setPower(pw)) Serial.println("power: 50 97 6E 7F");
}
```

Notice the second `strtol` argument is `nullptr`, so:
- The `num` flag from the parser is **ignored**.
- The base is 16, so `power 50`, `power 0x50`, and `power 50xyz` all parse
  the same (50), but `50xyz` is invalid input — the parser passes the whole
  string to `strtol`, which stops at `x` and returns `0x50`. The command then
  accepts it. In practice, use `power 50` (no `0x`).

Valid power values: `50`, `97`, `6E`, `7F`. Invalid values print
`power: 50 97 6E 7F` and do not change the power.

### Case sensitivity

Commands are **case-sensitive**. `arm` works; `ARM` prints
`unknown command; try 'help'`.

Power values are also case-sensitive: `6E` works, `6e` does not (parses as
`0x6e` = 110, which is not in the valid set). Use uppercase hex.

---

## Runtime state

The commands modify a `Runtime` struct defined in
[`include/commands.h`](../include/commands.h):

```cpp
struct Runtime {
  Protocol *proto  = nullptr;
  Radio    *radio  = nullptr;
  Inputs   *inputs = nullptr;
  ArmState *arm    = nullptr;

  bool     use_pots    = false;
  bool     sweeping    = false;
  uint32_t sweep_time  = 0;

  int      cmd_thr     = 0;      // -thr_limit..thr_limit
  int      cmd_st      = 0;      // -100..100
  int      thr_limit   = 30;     // 0..100
  uint32_t thr_time    = 0;

  uint32_t frames_sent = 0;
  uint32_t tx_errors   = 0;
};
```

The fields most relevant to commands:

| Field | Modified by | Used by |
|---|---|---|
| `use_pots` | `pot`, `serial` | `updateChannels` in `main.cpp` |
| `sweeping` | `sweep`, `stopsweep`, `freq` | `sweepStep` in `commands.cpp` |
| `cmd_thr` | `t`, `limit`, `x`, `pot`, `serial`, `arm`, `disarm`, timeout | `updateChannels` |
| `cmd_st` | `s`, `x`, `pot`, `serial`, `arm`, `disarm` | `updateChannels` |
| `thr_limit` | `limit` | `cmdThr`, `cmdLimit` |
| `thr_time` | `t`, `stopOutputs` | `updateChannels` (timeout check) |
| `frames_sent` | `loop` | `status`, `stats` |
| `tx_errors` | `loop` | `status`, `stats` |

Commands modify these fields; the RF loop reads them every frame. There is no
locking — commands and the RF loop run on the same core in the same thread,
so ordering is sequential. A command handler is never interrupted by
`loop()`, and vice versa. The only concurrency hazard is `diag`, which blocks
the loop for ~15 ms — see [diag](#diag).

---

## Command summary

Full list from `kCmds[]` in `src/commands.cpp`:

| Command | Argument | Effect | Disarms? |
|---|---|---|---|
| `arm` | — | Start arming sequence | Yes (resets to `ARMING`) |
| `disarm` | — | Stop output, return to `DISARMED` | Yes |
| `x` | — | Zero throttle and steering | No |
| `t` | `-100..100` | Set serial throttle (armed, serial mode only) | No |
| `s` | `-100..100` | Set steering | No |
| `limit` | `0..100` | Clamp serial throttle to ±n | No |
| `pot` | — | Switch to pot inputs | Yes |
| `serial` | — | Switch to serial inputs | Yes |
| `status` | — | Print full state | No |
| `stats` | — | Print frame counters | No |
| `diag` | — | One-frame RF diagnostic | No |
| `freq` | `-127..127` | Set FSCTRL0 offset, stop sweep | No |
| `sweep` | — | Start frequency sweep | No |
| `stopsweep` | — | Stop sweep, hold current freq | No |
| `power` | `50\|97\|6E\|7F` | Set PATABLE | No |
| `help` | — | List commands | No |

---

## Input mode commands

### `pot`

Switch to potentiometer inputs.

**Syntax:** `pot`

**Behavior:**

1. Call `stopOutputs(rt)` — zero `cmd_thr` and `cmd_st`, set `thr_time` to now.
2. Call `rt.arm->disarm()` — print `disarmed`, set state to `kDisarmed`.
3. Set `use_pots = true`.
4. Print `mode=pot`.

**Response:**

```
mode=pot
disarmed
```

Note the order: `disarmed` is printed by `ArmState::disarm` before `mode=pot`
is printed by the command handler. In the terminal, `disarmed` appears first.

**Side effects:**

- The transmitter is disarmed. You must send `arm` to re-arm.
- Throttle and steering are zeroed in serial state, but in pot mode they
  come from the ADC, not from `cmd_thr`/`cmd_st`. The zeroing is a safety
  measure in case the mode is switched back to serial.
- The calibration print starts:
  ```
  mV st=... th=... aux=...
  ```
  every 500 ms.

**Errors:** None. `pot` always succeeds.

### `serial`

Switch to serial inputs.

**Syntax:** `serial`

**Behavior:**

1. Call `stopOutputs(rt)`.
2. Call `rt.arm->disarm()`.
3. Set `use_pots = false`.
4. Print `mode=serial`.

**Response:**

```
mode=serial
disarmed
```

**Side effects:**

- The transmitter is disarmed. Must send `arm` to re-arm.
- The calibration print stops.
- Throttle and steering now come from `cmd_thr`/`cmd_st` (both zero until
  you send `t`/`s`).

**Errors:** None.

### Why both modes disarm

Switching input source while armed could cause a sudden throttle jump. For
example, if `cmd_thr` is 50 and you switch to pot mode, the pot might be at
minimum, causing an instant drop from 50% to 0% throttle. Or in reverse: if
the pot is at 100% and you switch to serial mode, `cmd_thr` is 0, so the
throttle drops instantly.

Both cases are dangerous. The firmware forces disarming on mode switch to
require explicit re-arming, which gives the pilot time to confirm the stick
position before the model moves.

---

## Arming commands

### `arm`

Start the arming sequence.

**Syntax:** `arm`

**Behavior:**

1. Call `stopOutputs(rt)` — zero `cmd_thr` and `cmd_st`.
2. Call `rt.arm->start()` — set state to `kArming`, record `arm_start_`, print
   `arming: throttle neutral`.

**Response:**

```
arming: throttle neutral
```

**Subsequent behavior (in `loop`):**

- On each frame, `arm.update(th, rt.use_pots)` checks whether throttle is
  neutral:
  - **Serial mode:** `th` comes from `percentToCh(cmd_thr)`. Since `arm`
    just zeroed `cmd_thr`, `th = kChMid = 1023`. The check
    `|th - 1023| <= 40` passes immediately. The timer starts.
  - **Pot mode:** `th` comes from `Inputs::readAxis(inputs.th)`. If the pot
    is not at center, the check fails and `arm_start_` is reset to now. The
    timer does not advance until the pot returns to center.
- Once `millis() - arm_start_ >= cfg::kArmMs` (3000 ms), the state transitions
  to `kArmed` and prints `ARMED`.

**Neutral band:** `ArmState::update` uses:

```cpp
constexpr uint16_t kNeutralBand = 40;
bool neutral = abs((int)throttle_ch - (int)Protocol::kChMid) <= kNeutralBand;
```

Throttle must be within ±40 channel units of `kChMid` (1023). In pot mode
this requires `deadband` to be large enough to swallow center noise; see
[CALIBRATION.md](CALIBRATION.md#calibration-and-arming).

**Errors:** None. `arm` always starts the sequence; whether it completes
depends on the throttle position.

### `disarm`

Stop RF output immediately.

**Syntax:** `disarm`

**Behavior:**

1. Call `stopOutputs(rt)` — zero `cmd_thr` and `cmd_st`.
2. Call `rt.arm->disarm()` — set state to `kDisarmed`, print `disarmed`.

**Response:**

```
disarmed
```

**Side effects:**

- Throttle channel is forced to `kChMid` on the next frame (see
  `updateChannels`: `proto.channels[1] = arm.armed() ? th : kChMid`).
- Steering and aux continue to pass through (see [Safety and side
  effects](#safety-and-side-effects)).
- No new arming sequence starts automatically — you must send `arm`.

**Errors:** None.

### Auto-arming at boot

`setup()` calls `arm.start()` at the end:

```cpp
digitalWrite(pins::kTe, HIGH);
arm.start();
```

So the firmware always starts in `ARMING` after a reset. In serial mode,
`cmd_thr` is 0, so arming completes 3 s after boot. In pot mode, arming
completes 3 s after the throttle pot returns to center.

**Consequence:** if you reflash and the throttle pot is off-center, the
firmware will not arm. Check the LED — blinking means `ARMING` or `DISARMED`,
solid means `ARMED`.

---

## Throttle and steering commands

### `t`

Set serial throttle.

**Syntax:** `t <-100..100>`

**Argument:** integer in `-100..100`. Percent of `thr_limit`... no, percent of
the full channel range, **clamped to `±thr_limit`**.

**Behavior:**

```cpp
void cmdThr(Runtime& rt, const char*, bool has_num, long num) {
  if (!has_num) { Serial.println("t <-100..100>"); return; }
  if (rt.use_pots || !rt.arm->armed()) {
    Serial.println("ignored: not armed in serial mode");
    return;
  }
  rt.cmd_thr  = constrain((int)num, -rt.thr_limit, rt.thr_limit);
  rt.thr_time = millis();
  Serial.printf("t=%d\n", rt.cmd_thr);
}
```

Steps:

1. If no numeric argument: print usage, do not change state.
2. If in pot mode: print `ignored: not armed in serial mode`, do not change
   state. (The message is misleading when `use_pots` is true — the transmitter
   may be armed, but `t` is ignored because pot mode is active. Read the
   message as "ignored: wrong mode or not armed".)
3. If not armed: same message, do not change state.
4. Otherwise: clamp `num` to `±rt.thr_limit`, store it, update `thr_time`,
   print the resulting value.

**Response (success):**

```
t=25
```

Where `25` is the **clamped** value, which may differ from the argument. For
example, with `thr_limit = 30`, `t 50` prints `t=30`.

**Response (failure):**

| Condition | Output |
|---|---|
| No argument | `t <-100..100>` |
| Pot mode | `ignored: not armed in serial mode` |
| Disarmed | `ignored: not armed in serial mode` |

**Timeout:** `thr_time` is used by `updateChannels` in `main.cpp`:

```cpp
if(rt.cmd_thr && millis()-rt.thr_time>cfg::kThrHoldMs){
    rt.cmd_thr=0;
    Serial.println("t=0 (timeout)");
}
```

If no new `t` command arrives for 2 seconds (`cfg::kThrHoldMs`), and `cmd_thr`
is non-zero, throttle resets to 0 and the firmware prints `t=0 (timeout)`.

The timeout does **not** apply to `cmd_st` (steering). Steering holds its
value until changed.

**Clamping behavior:**

`constrain((int)num, -rt.thr_limit, rt.thr_limit)` means:

- With `thr_limit = 30`, `t 50` sets `cmd_thr = 30`.
- With `thr_limit = 30`, `t -50` sets `cmd_thr = -30`.
- With `thr_limit = 0`, `t 50` sets `cmd_thr = 0`.
- With `thr_limit = 100`, `t 50` sets `cmd_thr = 50`.

`thr_limit` is set by the `limit` command and defaults to `cfg::kThrLimitDefault`
(30).

**Channel mapping:**

`cmd_thr` is converted to a channel value by `percentToCh`:

```cpp
uint16_t percentToCh(int pct) {
  long span = Protocol::kChMax - Protocol::kChMid;
  return Protocol::kChMid + (long)pct * span / 100;
}
```

- `t 0` → `1023` (`kChMid`)
- `t 30` → `1023 + 30 × 853 / 100 = 1023 + 255 = 1278`
- `t 100` → `1023 + 853 = 1876` (`kChMax`)
- `t -30` → `1023 - 255 = 768`
- `t -100` → `1023 - 853 = 170` (`kChMin`)

**No timeout in pot mode:** The timeout only runs in serial mode because the
check is inside the `else` branch of `if(rt.use_pots)`. In pot mode, the pot
value is read fresh every frame; there is no state to time out.

### `s`

Set steering.

**Syntax:** `s <-100..100>`

**Argument:** integer in `-100..100`. Clamped to that range (not to
`thr_limit`).

**Behavior:**

```cpp
void cmdSteer(Runtime& rt, const char*, bool has_num, long num) {
  if (!has_num) { Serial.println("s <-100..100>"); return; }
  rt.cmd_st = constrain((int)num, -100, 100);
  Serial.printf("s=%d\n", rt.cmd_st);
}
```

- **No arming check.** Steering works in any state (armed, arming, disarmed)
  and any mode (serial, pot). This is intentional — steering is often used
  for pre-flight centering without arming.
- **No timeout.** Steering holds until changed.
- **No interaction with `thr_limit`.**

**Response:**

```
s=-40
```

**Channel mapping:** same `percentToCh`, but `cmd_st` is not clamped by
`thr_limit`:

- `s 0` → 1023
- `s 50` → 1023 + 426 = 1449
- `s 100` → 1876
- `s -50` → 1023 - 426 = 597
- `s -100` → 170

### `x`

Stop outputs immediately.

**Syntax:** `x`

**Behavior:**

```cpp
void cmdX(Runtime& rt, const char*, bool, long) {
  stopOutputs(rt);
  Serial.println("stop");
}

void stopOutputs(Runtime& rt) {
  rt.cmd_thr  = 0;
  rt.cmd_st   = 0;
  rt.thr_time = millis();
}
```

- Sets `cmd_thr = 0`, `cmd_st = 0`.
- Updates `thr_time` so the timeout message does not fire spuriously.
- Prints `stop`.

**Response:**

```
stop
```

**Side effects:**

- On the next frame, throttle and steering channels go to `kChMid`.
- Does **not** disarm. The transmitter remains `ARMED`; you can send `t`/`s`
  again immediately.
- In pot mode, `x` has no visible effect on the RF output — the pot values
  take priority in `updateChannels`. The `cmd_thr`/`cmd_st` zeros only matter
  if you switch back to serial mode.

**Common use:** Emergency stop. Send `x` if the model is doing something
unexpected and you want throttle to zero without disarming.

**Does not replace `disarm`:** If you want to stop transmitting entirely, use
`disarm`. `x` only zeroes the channel values; the RF link stays up.

### `limit`

Set the throttle clamp.

**Syntax:** `limit <0..100>`

**Argument:** integer in `0..100`. Clamped to that range.

**Behavior:**

```cpp
void cmdLimit(Runtime& rt, const char*, bool has_num, long num) {
  if (!has_num) { Serial.println("limit <0..100>"); return; }
  rt.thr_limit = constrain((int)num, 0, 100);
  rt.cmd_thr   = constrain(rt.cmd_thr, -rt.thr_limit, rt.thr_limit);
  Serial.printf("limit=%d\n", rt.thr_limit);
}
```

- Sets `thr_limit` to the clamped value.
- **Re-clamps `cmd_thr` to the new limit.** If `cmd_thr` was 50 and you send
  `limit 20`, `cmd_thr` becomes 20 immediately.
- Prints the resulting value.

**Response:**

```
limit=20
```

**Side effects:**

- `t` commands in the future are clamped to the new limit.
- Existing `cmd_thr` is re-clamped (not zeroed) — the new limit takes effect
  on the next `t` command or immediately if `cmd_thr` exceeded it.
- `thr_limit` persists across `arm`/`disarm`/`x`. It is **not** reset by
  `stopOutputs`.
- `thr_limit` is **not** applied to `s` (steering) or to pot inputs.

**Default:** `cfg::kThrLimitDefault = 30`.

**Typical use:** Set `limit 100` for full throttle authority, or `limit 20`
for bench testing. The limit is a safety cap, not a rate — it prevents a
single `t 100` command from commanding full throttle.

---

## Status and diagnostic commands

### `status`

Print the current runtime state.

**Syntax:** `status`

**Behavior:** Prints one line with all relevant fields:

```cpp
void cmdStatus(Runtime& rt, const char*, bool, long) {
  Serial.printf(
      "state=%s mode=%s freq=%d power=%02X limit=%d thr=%d st=%d frames=%u "
      "errors=%u\n",
      rt.arm->name(), rt.use_pots ? "pot" : "serial", rt.radio->freq(),
      rt.radio->power(), rt.thr_limit, rt.cmd_thr, rt.cmd_st,
      (unsigned)rt.frames_sent, (unsigned)rt.tx_errors);
}
```

**Response:**

```
state=ARMED mode=serial freq=0 power=50 limit=30 thr=25 st=-40 frames=1234 errors=0
```

Field meanings:

| Field | Value | Notes |
|---|---|---|
| `state` | `DISARMED`, `ARMING`, or `ARMED` | From `ArmState::name()` |
| `mode` | `pot` or `serial` | From `rt.use_pots` |
| `freq` | `-127..127` | FSCTRL0 offset |
| `power` | hex | PATABLE byte |
| `limit` | `0..100` | Current throttle clamp |
| `thr` | `-thr_limit..thr_limit` | Serial throttle state (not the channel value) |
| `st` | `-100..100` | Serial steering state (not the channel value) |
| `frames` | integer | Frames sent since boot |
| `errors` | integer | Frames where TX FIFO was non-empty after `send` |

**Note on `thr`/`st` values:** These are the serial-state values, not the
mapped channel values. In pot mode, `thr` and `st` reflect the last `t`/`s`
commands (which are ignored in pot mode), **not** the pot readings. To read
the pot values, use the `mV` print (only active in pot mode) or the
calibration workflow in [CALIBRATION.md](CALIBRATION.md).

To get the mapped channel value, compute it:

- Channel = `1023 + thr × 853 / 100` (for `thr` in `-100..100`)

Or use `diag`, which sends one frame and reports the MARCSTATE, but does not
print the channel values directly.

**Side effects:** None. `status` is read-only.

### `stats`

Print frame counters.

**Syntax:** `stats`

**Behavior:**

```cpp
void cmdStats(Runtime& rt, const char*, bool, long) {
  Serial.printf("frames=%u tx_errors=%u uptime_ms=%u\n",
                (unsigned)rt.frames_sent, (unsigned)rt.tx_errors,
                (unsigned)millis());
}
```

**Response:**

```
frames=1234 tx_errors=0 uptime_ms=24680
```

**Field meanings:**

| Field | Value |
|---|---|
| `frames` | Frames sent since boot |
| `tx_errors` | Frames where `TXBYTES != 0` after `radio.send()` |
| `uptime_ms` | Milliseconds since boot |

**Side effects:** None.

**Interpreting `tx_errors`:**

In `loop()`:

```cpp
radio.send(p,sizeof(p),proto.nextChannel());
rt.frames_sent++;
if(radio.txBytes()!=0) rt.tx_errors++;
```

After `radio.send()` (which strobes `SIDLE`, writes FIFO, strobes `STX`), the
firmware immediately reads `TXBYTES`. If the FIFO was not fully drained, the
counter increments.

On a healthy radio and a quiet 2.4 GHz band, `tx_errors` stays at 0 or grows
very slowly. If it grows steadily (more than a few per minute), the radio is
having trouble transmitting — check for:

- Interference from nearby 2.4 GHz sources (Wi-Fi, Bluetooth, other TX).
- Antenna problems (disconnected, poor VSWR).
- CC2500 power supply issues (brownouts during TX).

A high `tx_errors` count does not necessarily mean the receiver is not
receiving — it means the CC2500 is not draining its FIFO as expected, which
usually indicates a physical-layer issue.

### `diag`

Send one frame and report the radio state during and after transmission.

**Syntax:** `diag`

**Behavior:**

```cpp
void cmdDiag(Runtime& rt, const char*, bool, long) {
  uint8_t p[Protocol::kPacketSize];
  rt.proto->buildPacket(p);
  rt.radio->send(p, sizeof(p), rt.proto->nextChannel());
  delayMicroseconds(2000);
  uint8_t during = rt.radio->marcState();
  delay(15);
  uint8_t after = rt.radio->marcState();
  uint8_t left  = rt.radio->txBytes();
  Serial.printf("during=%02X after=%02X txbytes=%u TE=%d RE=%d freq=%d\n",
                during, after, left, digitalRead(pins::kTe),
                digitalRead(pins::kRe), rt.radio->freq());
}
```

**Sequence:**

1. Build a packet (same as a normal frame).
2. `radio.send()` — tune, write FIFO, strobe `STX`.
3. `delayMicroseconds(2000)` — 2 ms wait.
4. Read `MARCSTATE` → `during`.
5. `delay(15)` — 15 ms wait.
6. Read `MARCSTATE` → `after`.
7. Read `TXBYTES` → `left`.
8. Read `TE` and `RE` pins.
9. Read `freq` from radio.

**Response:**

```
during=13 after=01 txbytes=0 TE=1 RE=0 freq=0
```

**Field meanings:**

| Field | Expected value | Meaning |
|---|---|---|
| `during` | `13` | MARCSTATE during TX (0x13 = TX) |
| `after` | `01` | MARCSTATE after TX (0x01 = IDLE) |
| `txbytes` | `0` | FIFO drained |
| `TE` | `1` | PA enable HIGH |
| `RE` | `0` | LNA enable LOW |
| `freq` | `0` | FSCTRL0 offset |

**Abnormal values:**

| Field | Value | Interpretation |
|---|---|---|
| `during` | `01` | TX never started — `STX` strobe lost, or chip not responding |
| `during` | `00` | Chip in SLEEP — SPI issue or brownout |
| `after` | `13` | Still transmitting after 17 ms — packet did not complete |
| `txbytes` | `> 0` | FIFO not drained — packet did not transmit or chip stalled |
| `TE` | `0` | PA enable not HIGH — wiring issue |
| `RE` | `1` | LNA enable HIGH — wiring issue or wrong firmware build |

**Blocking behavior:** `diag` blocks for 17 ms (2 ms + 15 ms). At the normal
frame period of 19.9 ms, this stalls the RF loop for nearly one full frame.
The next frame fires immediately after `diag` returns because of the timing
resync in `loop()`:

```cpp
if((int32_t)(micros()-next)>(int32_t)Protocol::kPeriodUs) next=micros()+Protocol::kPeriodUs;
```

So `diag` produces a ~20 ms gap in the RF stream. The receiver may notice the
gap; if the receiver has a short loss-of-signal timeout, it may enter failsafe
for a moment. Do not send `diag` while flying — it is a bench diagnostic.

**The `freq` field in the `diag` output** is `rt.radio->freq()`, the current
FSCTRL0 offset. It is **not** the channel frequency. To see the channel
frequency, compute it from `nextChannel()` and the hop table — see
[PROTOCOL.md](PROTOCOL.md#channel-selection).

**Side effects:** `diag` sends one frame on the air. If the transmitter is
armed, that frame carries the current throttle and steering values. If you
send `diag` while armed with throttle at 50%, the model will respond. Use
`diag` on the bench only, or disarm first.

### `help`

Print the command list.

**Syntax:** `help`

**Behavior:**

```cpp
void cmdHelp(Runtime&, const char*, bool, long) {
  for (const auto& c : kCmds) Serial.printf("  %-10s %s\n", c.name, c.help);
}
```

**Response:**

```
  arm        start arming sequence
  disarm     disarm immediately
  x          stop outputs
  t          t <-100..100> throttle percent
  s          s <-100..100> steering percent
  limit      limit <0..100> throttle clamp
  pot        use potentiometer inputs
  serial     use serial inputs
  status     print current state
  stats      print frame counters
  diag       one-frame RF diagnostic
  freq       freq <n> FSCTRL0 offset
  sweep      sweep freq -100..100
  stopsweep  stop frequency sweep
  power      power <50|97|6E|7F>
  help       list commands
```

**Side effects:** None.

---

## RF tuning commands

### `freq`

Set the CC2500 frequency offset.

**Syntax:** `freq <-127..127>`

**Argument:** integer in `-127..127`. Clamped to that range by
`Radio::setFreq`.

**Behavior:**

```cpp
void cmdFreq(Runtime& rt, const char*, bool has_num, long num) {
  if (!has_num) { Serial.println("freq <n>"); return; }
  rt.sweeping = false;
  setFreq(rt, (int)num);
}

void setFreq(Runtime& rt, int f) { rt.radio->setFreq(f); }
```

`Radio::setFreq`:

```cpp
void Radio::setFreq(int f) {
  freq_tune_ = constrain(f, -127, 127);
  strobe(kSidle);
  writeReg(kFsctrl0, (uint8_t)(int8_t)freq_tune_);
  Serial.printf("freq=%d\n", freq_tune_);
}
```

**Response:**

```
freq=-20
```

Where the printed value is the clamped offset, which may differ from the
argument.

**Side effects:**

- **Stops any active sweep.** If a sweep is running, `freq` cancels it and
  sets the new offset. The sweep will not resume.
- Tunes `FSCTRL0` to the signed 8-bit offset. The CC2500 interprets this as
  a frequency adjustment in units of ~1.5 kHz (datasheet section 14.1).
- Does **not** affect the hop table. Only the current offset.

**Typical use:**

- `freq -30` — try a -30 offset to compensate for a crystal that reads high.
- `freq 0` — reset to default.
- Combined with `sweep` for systematic search.

**Range notes:**

- `freq -128` clamps to -127.
- `freq 128` clamps to 127.
- `freq 0` is the compiled default (`cfg::kFreqTuneDefault`).

**Crystal mismatch:** The offset is relative to the FSCTRL0 register's
default (0). A 26 MHz crystal that runs 10 ppm fast will need a small offset
to align with a receiver whose crystal runs 10 ppm slow. The exact offset
depends on the frequency and the mismatch; ±20 is usually enough for
"identical" crystals from the same batch, ±100 for mismatched ones.

### `sweep`

Start a frequency sweep.

**Syntax:** `sweep`

**Behavior:**

```cpp
void cmdSweep(Runtime& rt, const char*, bool, long) {
  rt.sweeping = true;
  rt.sweep_time = millis();
  setFreq(rt, -cfg::kSweepMax);
}
```

- Set `sweeping = true`, `sweep_time = now`.
- Tune FSCTRL0 to `-cfg::kSweepMax` (-100).

**Response:** `freq=-100` (from `setFreq`).

**Subsequent behavior (in `loop`):**

`sweepStep(rt)` is called once per frame:

```cpp
void sweepStep(Runtime& rt) {
  if (!rt.sweeping || millis() - rt.sweep_time < cfg::kSweepDwellMs) return;
  rt.sweep_time = millis();
  int next = rt.radio->freq() + cfg::kSweepStep;
  if (next > cfg::kSweepMax) {
    rt.sweeping = false;
    Serial.println("sweep done");
    setFreq(rt, cfg::kFreqTuneDefault);
    return;
  }
  setFreq(rt, next);
}
```

- Every 3000 ms (`cfg::kSweepDwellMs`), advance FSCTRL0 by 10
  (`cfg::kSweepStep`).
- When the next value would exceed 100, stop the sweep, print `sweep done`,
  and reset FSCTRL0 to `cfg::kFreqTuneDefault` (0).

**Sweep profile:**

| Step | Time (s) | Freq | Response |
|---|---|---|---|
| 1 | 0 | -100 | `freq=-100` (from initial `setFreq`) |
| 2 | 3 | -90 | `freq=-90` |
| 3 | 6 | -80 | `freq=-80` |
| ... | ... | ... | ... |
| 20 | 57 | 90 | `freq=90` |
| 21 | 60 | 100 | `freq=100` |
| — | 63 | — | `sweep done` then `freq=0` |

Total duration: 21 steps × 3 s = 63 seconds. The sweep visits 21 distinct
offsets (-100, -90, ..., +100), dwelling 3 seconds at each. This gives the
receiver enough time to re-link at each frequency.

**Side effects:**

- The firmware **continues to transmit** during the sweep. The sweep only
  changes the frequency offset; the RF output stays on. If the transmitter
  is armed, the receiver will see the throttle/steering values changing
  frequency. On the bench with an unbound receiver, this is fine. In flight,
  do not sweep.
- Sending `freq` during a sweep stops the sweep.
- Sending `stopsweep` during a sweep stops the sweep without resetting to 0.
- Sending `sweep` while a sweep is already running restarts it from -100.

**Use case:** Crystal mismatch between TX and RX. If the receiver works at
`freq -20` but not at `freq 0`, the TX crystal is likely 20 kHz high or the
RX crystal is 20 kHz low. The sweep finds this offset automatically. Once
found, use `stopsweep` to hold the offset, or note the frequency and set it
explicitly with `freq`.

### `stopsweep`

Stop the frequency sweep and hold the current offset.

**Syntax:** `stopsweep`

**Behavior:**

```cpp
void cmdStopSweep(Runtime& rt, const char*, bool, long) {
  rt.sweeping = false;
  Serial.printf("held at freq=%d\n", rt.radio->freq());
}
```

- Set `sweeping = false`.
- Print the current FSCTRL0 offset.

**Response:**

```
held at freq=-20
```

**Side effects:**

- The sweep stops.
- The current offset is **preserved** (unlike `sweep done`, which resets to 0).
- Use `freq 0` to explicitly reset if desired.

**Typical workflow:**

1. Send `sweep`.
2. Watch the `freq=N` messages. When the receiver links (you observe servo
   movement or telemetry), note the current offset.
3. Send `stopsweep` immediately to lock in that offset.
4. Verify with `status` that `freq` matches what you noted.
5. Optionally, note the offset and set it explicitly with `freq <n>` on
   subsequent boots. `freq` is not persisted across reboots.

**Limitation:** There is no automatic detection of the receiver linking.
You must watch for the moment and send `stopsweep` manually. If the receiver
links and the sweep continues past the working frequency, you will need to
run the sweep again.

### `power`

Set the CC2500 PATABLE output power byte.

**Syntax:** `power <hex>`

**Argument:** hex value in `50`, `97`, `6E`, or `7F`. **Not** base-10.

**Behavior:**

```cpp
void cmdPower(Runtime& rt, const char *arg, bool, long) {
  if(!arg){ Serial.println("power <50|97|6E|7F>"); return; }
  uint8_t pw=(uint8_t)strtol(arg,nullptr,16);
  if(!rt.radio->setPower(pw)) Serial.println("power: 50 97 6E 7F");
}
```

`Radio::setPower`:

```cpp
bool Radio::setPower(uint8_t p) {
  if (p != 0x50 && p != 0x97 && p != 0x6E && p != 0x7F) return false;
  power_ = p;
  strobe(kSidle);
  writeReg(kPatable, p);
  Serial.printf("power=%02X\n", p);
  return true;
}
```

**Response (valid):**

```
power=50
```

**Response (invalid):**

```
power: 50 97 6E 7F
```

**Argument parsing notes:**

The argument is parsed as hex with `strtol(arg, nullptr, 16)`. This means:

- `power 50` → 0x50 (80 decimal) → valid.
- `power 0x50` → 0x50 (the `0x` prefix is accepted by `strtol` with base 16).
- `power 6E` → 0x6E (110 decimal) → valid.
- `power 6e` → 0x6e (110 decimal) → valid, but the check compares against
  `0x6E`, which is the same value. Both work.
- `power 50xyz` → 0x50 (parsing stops at `x`) → valid, but `xyz` is ignored.
- `power -50` → 0xFFFFFF50 (negative overflow) → cast to `uint8_t` = 0x50 →
  valid.
- `power 51` → 0x51 (81 decimal) → invalid, prints error.

**Valid values:**

| Hex | Decimal | Approx. output (CC2500 datasheet) |
|---|---|---|
| `50` | 80 | ~-30 dBm before PA |
| `97` | 151 | ~-16 dBm before PA |
| `6E` | 110 | ~-8 dBm before PA |
| `7F` | 127 | ~0 dBm before PA |

With the PA/LNA module, actual output is higher. Start at `50` and increase
only if needed.

**Side effects:**

- Sets `PATABLE` to the new value. Takes effect on the next frame.
- Persists across `arm`/`disarm`/`x`/`freq`/`sweep`. Not reset.
- Not persisted across reboots — the compiled default
  (`cfg::kRfPowerDefault = 0x50`) takes effect after every reset.

**RF safety:**

- Higher power increases range but also interference and power draw.
- At `power 7F`, the PA draws ~200 mA during TX. Confirm the USB port can
  supply this (it can; 500 mA is standard).
- Never transmit at high power without an antenna or dummy load.

---

## Meta commands

### `help`

See [help](#help) above.

### Unknown commands

Any command not in `kCmds[]`:

```cpp
const Cmd* c = findCommand(cmd);
if (!c) { Serial.println("unknown command; try 'help'"); return; }
```

**Response:**

```
unknown command; try 'help'
```

Common typos:

| Typo | Likely intended | Note |
|---|---|---|
| `ARM` | `arm` | Case-sensitive |
| `thr 25` | `t 25` | Command names are short |
| `steer 50` | `s 50` | Same |
| `throttle 25` | `t 25` | No long names |
| `stop` | `x` or `disarm` | `stop` is not a command |
| `reset` | — | Not implemented |
| `bind` | — | Not implemented |

---

## Response formats

### One-line responses

Most commands print a single line. Examples:

```
stop
disarmed
mode=pot
mode=serial
t=25
s=-40
limit=20
state=ARMED mode=serial freq=0 power=50 limit=30 thr=25 st=-40 frames=1234 errors=0
frames=1234 tx_errors=0 uptime_ms=24680
during=13 after=01 txbytes=0 TE=1 RE=0 freq=0
freq=-20
freq=-100
held at freq=-20
sweep done
power=50
arming: throttle neutral
ARMED
disarmed
```

### Multi-line responses

Two commands produce multi-line output:

- `help` — one line per command.
- `pot` — `mode=pot` followed by `disarmed` (two lines, order reversed by
  `ArmState::disarm` printing before the command handler).

### Asynchronous messages

Some messages are printed by the RF loop, not in response to a command:

| Message | Trigger |
|---|---|
| `t=0 (timeout)` | Serial throttle timed out after 2 s |
| `t=0 (timeout)` | `stopOutputs` called (not printed) |
| `ARMED` | Arming sequence completed |
| `disarmed` | `ArmState::disarm` called |
| `arming: throttle neutral` | `ArmState::start` called |
| `freq=N` | `Radio::setFreq` called (from `freq` or `sweepStep`) |
| `sweep done` | Sweep finished |
| `mV st=... th=... aux=...` | Pot mode calibration print (every 500 ms) |
| `CC2500 not found` | `radio.init()` failed (every 1 s until success) |
| `radio: MARCSTATE=SLEEP, reinit` | Health check found SLEEP |
| `ID=...` | Boot banner (once at startup) |
| `CC2500 PARTNUM=... VERSION=...` | Boot banner (once at startup) |

These messages appear on the serial output interleaved with command responses.
If you are scripting, filter by prefix rather than reading line by line.

### Example session

```
> status
state=DISARMED mode=serial freq=0 power=50 limit=30 thr=0 st=0 frames=100 errors=0
> arm
arming: throttle neutral
> status
state=ARMING mode=serial freq=0 power=50 limit=30 thr=0 st=0 frames=250 errors=0
(the firmware prints `ARMED` on its own after 3 s)
ARMED
> status
state=ARMED mode=serial freq=0 power=50 limit=30 thr=0 st=0 frames=400 errors=0
> t 25
t=25
> t 25
t=25
> (2 seconds pass with no `t`)
t=0 (timeout)
> status
state=ARMED mode=serial freq=0 power=50 limit=30 thr=0 st=0 frames=500 errors=0
> disarm
disarmed
```

---

## Error messages

All error messages are printed by the command handlers or the parser:

| Message | Trigger | Command |
|---|---|---|
| `unknown command; try 'help'` | Unrecognised command name | Any |
| `line too long` | Line exceeded 63 characters | Parser |
| `t <-100..100>` | Missing or non-numeric argument | `t` |
| `s <-100..100>` | Missing or non-numeric argument | `s` |
| `limit <0..100>` | Missing or non-numeric argument | `limit` |
| `freq <n>` | Missing or non-numeric argument | `freq` |
| `power <50\|97\|6E\|7F>` | Missing argument | `power` |
| `power: 50 97 6E 7F` | Invalid power value | `power` |
| `ignored: not armed in serial mode` | `t` while disarmed or in pot mode | `t` |

### "ignored" message nuance

The `t` command prints `ignored: not armed in serial mode` in two cases:

1. `use_pots == true` (pot mode active)
2. `arm.armed() == false` (disarmed or arming)

The message is misleading in case 1 — the transmitter may be armed, but `t`
is ignored because pot mode takes priority. Read it as "ignored: wrong mode
or not armed".

To confirm which case:

- Send `status`. Check `mode=` and `state=`.
- If `mode=pot` and `state=ARMED`, you are in case 1. Send `serial` first.
- If `mode=serial` and `state=DISARMED` or `ARMING`, you are in case 2. Send
  `arm` first.

### Error message robustness

Error messages are **printed**, not returned. They do not affect exit codes
(there are none). If you are scripting, detect errors by parsing the response
text.

---

## Safety and side effects

### What commands can do to the RF output

| Command | Throttle | Steering | Armed state | Frequency | Power |
|---|---|---|---|---|---|
| `arm` | Zero | Preserved | → ARMING | — | — |
| `disarm` | Zero | Preserved | → DISARMED | — | — |
| `x` | Zero | Zero | — | — | — |
| `t` | Set (clamped) | — | — | — | — |
| `s` | — | Set | — | — | — |
| `limit` | Re-clamp | — | — | — | — |
| `pot` | Zero (serial) | Zero (serial) | → DISARMED | — | — |
| `serial` | Zero (serial) | Zero (serial) | → DISARMED | — | — |
| `freq` | — | — | — | Set | — |
| `sweep` | — | — | — | → -100 | — |
| `stopsweep` | — | — | — | Hold | — |
| `power` | — | — | — | — | Set |

### Disarming and channel values

When disarmed, the throttle channel is forced to `kChMid`:

```cpp
proto.channels[1] = arm.armed() ? th : Protocol::kChMid;
```

**Steering and aux are not forced.** In `updateChannels`:

```cpp
proto.channels[0] = st;    // steering — always passed through
proto.channels[1] = arm.armed() ? th : Protocol::kChMid;  // throttle — gated
proto.channels[2] = aux;   // aux — always passed through
```

This means:

- **Steering moves servos even while disarmed.** If the receiver interprets
  steering as a control surface, moving the steering stick while disarmed
  will deflect the surface. On a model with a steering servo, this is
  usually harmless — the servo moves but the motor is off.
- **Aux moves outputs even while disarmed.** If the receiver has an aux
  channel driving something (lights, servo, mode switch), moving the aux
  stick while disarmed will change it.
- **Throttle is gated by arming.** This is the primary safety interlock.

### `x` does not disarm

`x` zeroes throttle and steering but leaves the transmitter armed. The RF
link stays up; only the channel values change.

**Use `x`** when you want a quick stop without re-arming:

- During bench testing, to zero the outputs between tests.
- As an emergency stop if the model is responding unexpectedly but you want
  to keep the link up.

**Use `disarm`** when you want to stop transmitting entirely:

- Between flight sessions.
- When moving the model physically.
- When the transmitter will be idle for a while.

### `diag` sends a real frame

`diag` builds and transmits one full frame. If the transmitter is armed, that
frame carries the current throttle and steering values.

**Consequence:** `diag` while armed with `t 50` commands 50% throttle on the
wire. The receiver will respond. On a bench, this is fine. In flight, it could
be catastrophic.

**Recommendation:** Always `disarm` before `diag`, or ensure throttle is zero
(`t 0` or `x`).

### Frequency changes while armed

`freq`, `sweep`, and `stopsweep` change the FSCTRL0 offset while the
transmitter is armed. The receiver will lose lock if the offset moves beyond
its capture range, and may enter failsafe. If the transmitter is sending
50% throttle and the receiver enters failsafe (which typically commands zero
throttle or last-good value), the model may drop.

**Recommendation:** Do frequency tuning on the bench with the model secured,
or disarm first.

### Power changes while armed

`power` changes the PATABLE value while the transmitter is armed. The
transmitter continues sending; only the output power changes. This does not
cause failsafe, but it can surprise an observer — the range changes suddenly.

**Recommendation:** Set power before arming.

---

## Automation examples

### Sending commands one at a time

The reliable way to script the firmware is one command per write, with a
delay between them:

```bash
#!/bin/bash
PORT=/dev/ttyACM0

send() {
    echo "$1" > "$PORT"
    sleep 0.1
}

send "pot"
send "status"
send "arm"
```

The `sleep 0.1` gives the firmware time to process each command before the
next arrives. Without it, multiple commands sent in one `write` may be
processed over multiple frames and the responses may interleave.

### Waiting for specific responses

Use a read loop that filters for expected prefixes:

```bash
#!/bin/bash
PORT=/dev/ttyACM0

wait_for() {
    local pattern="$1"
    local timeout="$2"
    local start=$(date +%s)
    while true; do
        if timeout 0.5 cat "$PORT" | grep -q "$pattern"; then
            return 0
        fi
        local now=$(date +%s)
        if [ $((now - start)) -ge "$timeout" ]; then
            return 1
        fi
    done
}

echo "arm" > "$PORT"
if wait_for "^ARMED" 10; then
    echo "Armed successfully"
else
    echo "Arming timed out"
    exit 1
fi
```

`grep` anchors (`^ARMED`) ensure the message is a standalone line, not part
of a longer line.

### Parsing `status`

`status` returns a key=value line. Parse with `awk` or `sed`:

```bash
status=$(echo "status" > "$PORT"; sleep 0.2; cat "$PORT" | grep '^state=')
state=$(echo "$status" | sed -n 's/.*state=\([A-Z]*\).*/\1/p')
echo "Current state: $state"
```

Or with `awk`:

```bash
echo "status" > "$PORT"
sleep 0.2
cat "$PORT" | awk '/^state=/ {
    for (i = 1; i <= NF; i++) {
        split($i, kv, "=")
        if (kv[1] == "state") print kv[2]
    }
}'
```

### Python example

```python
import serial
import time

ser = serial.Serial('/dev/ttyACM0', 115200, timeout=1)

def send(cmd, wait=0.2):
    ser.write((cmd + '\n').encode())
    time.sleep(wait)
    return ser.read(ser.in_waiting).decode(errors='ignore')

def status():
    r = send('status')
    for line in r.splitlines():
        if line.startswith('state='):
            return dict(p.split('=') for p in line.split())
    return None

send('pot')
send('status')

# Wait for arming
for _ in range(50):  # up to 10 s
    s = status()
    if s and s['state'] == 'ARMED':
        print("Armed")
        break
    time.sleep(0.2)
else:
    print("Arming failed")
```

### Sending throttle

Throttle times out after 2 s. To hold a throttle value, resend every 1 s:

```bash
while true; do
    echo "t 25" > "$PORT"
    sleep 1
done
```

Send `t 0` to stop, or let the timeout fire:

```bash
echo "t 0" > "$PORT"
```

The timeout fires automatically if you stop sending. You do not need to send
`t 0` explicitly — but it produces a cleaner log.

### Sending a sweep and stopping

```bash
echo "sweep" > "$PORT"
# Watch for the frequency to match what works
while true; do
    line=$(timeout 1 cat "$PORT" | grep '^freq=')
    if [ -n "$line" ]; then
        echo "Current: $line"
    fi
    # Manual check: if receiver links, send stopsweep
    # (automatic link detection is not implemented)
done
```

Since there is no automatic link detection, sweeps are usually interactive:
watch the receiver, send `stopsweep` when it links.

---

## Troubleshooting

### Commands are echoed but not executed

- **Terminal is in local echo mode** (e.g. `screen` with echo on). Send a
  newline explicitly.
- **Command is case-sensitive.** `ARM` is not `arm`.
- **Line is too long.** Check the length — 63 characters is the limit. Very
  long commands print `line too long`.

### Commands execute but no response

- **Serial port not open** on the host. The firmware uses `setTxTimeoutMs(0)`
  so writes return immediately; if the host is not reading, output is lost.
  Reconnect the port.
- **Baud rate mismatch.** Must be 115200.
- **USB CDC not enumerated.** Check the device appears on the host.

### `t` is ignored

See [The "ignored" message nuance](#ignored-message-nuance). Check `status`
for `mode` and `state`.

### `diag` produces no output

- **Serial port not open** — see above.
- **Firmware crashed** — check `stats`. If `frames` stopped increasing, the
  RF loop is blocked. Look for a boot banner or error message.
- **The command did not reach the firmware** — check the terminal for echo.

### `power` rejects valid-looking values

- **Use the exact strings `50`, `97`, `6E`, `7F`.** `6e` is accepted (parses
  to the same value), but `6F`, `7E`, `80` are not.
- **No `0x` prefix needed.** `power 0x50` works because `strtol` with base 16
  accepts the prefix, but `power 50` is cleaner.

### `freq` does not change the effective frequency

- **`freq` only sets FSCTRL0.** The frequency change is small (~1.5 kHz per
  unit). A `freq 10` change is ~15 kHz, which is 0.0006% of the 2.4 GHz band
  — barely measurable. Large changes (`freq 100` = ~150 kHz) are needed to
  compensate for a significant crystal mismatch.
- **The hop table still applies.** FSCTRL0 is an **offset** on top of the
  channel frequency, not a replacement. The TX hops as usual; the offset
  shifts all hops by the same amount.
- **`freq` after `sweep`** — if a sweep is active, `freq` stops it and sets
  the offset. Confirm with `status` that `freq` shows the expected value.

### `sweep` runs forever

The sweep takes 63 seconds to complete (-100 to +100, 3 s per step, 21 steps).
If it seems to run forever, you may be re-sending `sweep` (which restarts it).
Wait 63 seconds without sending any `freq` or `stopsweep` commands.

### `arm` never prints `ARMED`

- **Serial mode:** `cmd_thr` is 0, so arming should complete in 3 s. If it does
  not, the firmware may not be processing frames — check `stats`. If `frames`
  is increasing, the loop is running; check that `arm.start()` was called
  (`status` shows `state=ARMING`).
- **Pot mode:** the throttle pot must be within ±40 channel units of 1023
  for 3 s. See [CALIBRATION.md](CALIBRATION.md#calibration-and-arming) for
  the mV tolerance analysis.
- **`arm` sent during a `diag`** — `diag` blocks for 17 ms, so the arm command
  might be processed on the next frame. Not usually a problem, but worth
  checking.

### `x` does not stop the model

- **Pot mode:** `x` only zeros the serial state (`cmd_thr`, `cmd_st`). The
  pot values continue to drive the channels. Use `disarm` to stop RF output.
- **Serial mode:** `x` zeroes `cmd_thr` and `cmd_st`. If the model is still
  moving, check:
  - Is the receiver in failsafe? Failsafe may command a non-zero value.
  - Is the receiver bound to a different transmitter?
  - Is there another source of RF in the area?

### Command rate limits

The firmware drains at most 64 bytes per frame (once per ~19.9 ms). This is
~3200 bytes/second of throughput. At ~10 bytes per command (including
terminator), that is ~320 commands per second — far above human typing speed.

However, if you **paste** a large block of commands, the host may send them
faster than the firmware drains them, and the serial RX buffer (~256 bytes)
can overflow. Symptoms:

- Some commands execute, others do not.
- Commands appear to be truncated.
- The firmware prints `line too long`.

Mitigation: send commands one at a time with a small delay (see
[Automation examples](#automation-examples)).

---

## Extending the command table

Adding a command is a one-line change to `kCmds[]` plus a handler function.
The pattern:

```cpp
// 1. Define the handler
void cmdMyCommand(Runtime& rt, const char *arg, bool has_num, long num) {
    // Access runtime state via `rt`.
    // `arg` is the raw argument string (or nullptr).
    // `has_num` is true if `arg` was fully numeric.
    // `num` is the parsed numeric value (valid only if has_num).
    Serial.println("mycommand done");
}

// 2. Add to the table
const Cmd kCmds[] = {
    // ... existing entries ...
    {"mycmd", cmdMyCommand, "my new command"},
};
```

### Conventions

- **Handler name** — `cmd<Command>` with PascalCase after `cmd`.
- **Help string** — short (fits in the `%-10s` column), no trailing period.
- **Argument checking** — check `has_num` for numeric commands; check `arg`
  for string commands.
- **No blocking** — avoid `delay()` in handlers; use state and timeouts.
- **No side effects on the RF loop** unless intended — commands run on the
  same thread as `loop()`.

### Example: `reset` command

```cpp
void cmdReset(Runtime& rt, const char*, bool, long) {
    rt.frames_sent = 0;
    rt.tx_errors = 0;
    Serial.println("counters reset");
}

// In kCmds[]:
{"reset", cmdReset, "reset counters"},
```

### Example: `mode` query

```cpp
void cmdMode(Runtime& rt, const char*, bool, long) {
    Serial.printf("mode=%s\n", rt.use_pots ? "pot" : "serial");
}

// In kCmds[]:
{"mode", cmdMode, "print input mode"},
```

### Testing a new command

1. Add the handler and table entry.
2. Rebuild (`pio run`).
3. Flash (`pio run -t upload`).
4. Open the serial monitor.
5. Send `help` — the new command should appear in the list.
6. Send the new command and verify the response.
7. Test edge cases: missing argument, invalid argument, wrong mode.
8. Add a section to this document (or update `docs/COMMANDS.md`).

---

## References

- [`src/commands.cpp`](../src/commands.cpp) — command handlers, `kCmds[]`,
  `handleLine`, `readSerial`
- [`include/commands.h`](../include/commands.h) — `Runtime` struct
- [`include/config.h`](../include/config.h) — `kSerialBuf`, `kSerialDrain`,
  `kThrHoldMs`, `kThrLimitDefault`, `kArmMs`, `kSweepStep`, `kSweepMax`,
  `kSweepDwellMs`, `kFreqTuneDefault`, `kRfPowerDefault`
- [`src/main.cpp`](../src/main.cpp) — `loop()` calls `readSerial`,
  `sweepStep`, `updateChannels`; timeout logic
- [`src/arm.cpp`](../src/arm.cpp) — `ArmState::start`, `disarm`, `update`
- [`src/radio.cpp`](../src/radio.cpp) — `Radio::setFreq`, `setPower`, `send`
- [`src/protocol.cpp`](../src/protocol.cpp) — packet build, channel mapping
- [PROTOCOL.md](PROTOCOL.md) — wire format, channel encoding, hop table
- [CALIBRATION.md](CALIBRATION.md) — pot calibration, arming analysis
- [WIRING.md](WIRING.md) — pin map, radio enable pins