# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

Version numbers are tracked here, not in a separate `VERSION` file. The
current version is the most recent `## [x.y.z]` section. See
[CONTRIBUTING.md](CONTRIBUTING.md#release-process) for the release process.

---

## Table of contents

- [Unreleased](#unreleased)
- [0.1.0](#010--2024-xx-xx)
- [Pre-release history](#pre-release-history)
- [Versioning policy](#versioning-policy)
- [Change categories](#change-categories)
- [Links](#links)

---

## [Unreleased]

This section collects changes that have been merged to `main` but not yet
released. It is the source of truth for the next release notes.

### Added

- **Table-driven serial command dispatcher.** Commands are now defined in
  `kCmds[]` with a name, handler, and help string. Adding a command is a
  one-line change. The `help` command prints the table automatically.
  (`src/commands.cpp`)

- **`status` command.** Prints the full runtime state as a single
  `key=value` line: arming state, mode, frequency offset, power, throttle
  limit, throttle and steering values, frame counter, and TX error counter.
  (`src/commands.cpp`)

- **`stats` command.** Prints frame counter, TX error counter, and uptime.
  Useful for monitoring link health without the full `status` output.
  (`src/commands.cpp`)

- **`help` command.** Lists every command with its help string. Replaces
  the previous behavior where the user had to guess the command set.
  (`src/commands.cpp`)

- **`Protocol`, `Radio`, `Inputs`, `ArmState` classes.** The previous
  sketch used file-scope globals for all state. The refactor moves state
  into classes with explicit ownership. This makes the code testable and
  makes the data flow visible. (`include/protocol.h`, `include/radio.h`,
  `include/inputs.h`, `include/arm.h`, and their `.cpp` counterparts.)

- **`Runtime` struct.** Groups command-layer state (`cmd_thr`, `cmd_st`,
  `thr_limit`, `use_pots`, `sweeping`, `sweep_time`, `frames_sent`,
  `tx_errors`) into a single struct passed by reference to command
  handlers. Replaces the scattered globals in the original sketch.
  (`include/commands.h`)

- **Deadband support.** New `deadband` field in `Axis`. Readings within
  `±deadband` of `mid_mv` snap to `mid_mv` before the linear map. Removes
  center jitter without affecting the rest of the range.
  (`include/inputs.h`, `src/inputs.cpp`)

- **Expo support.** New `expo` field in `Axis` (float `0.0..1.0`). Blends
  linear and cubic response around the midpoint. Applied after the linear
  map, before `reverse`. (`include/inputs.h`, `src/inputs.cpp`)

- **Radio health check.** `Radio::healthy()` is called once per frame. If
  `MARCSTATE` reports `SLEEP` after a configurable interval, the driver
  reinitialises the CC2500 and logs `radio: MARCSTATE=SLEEP, reinit`.
  Recovers from transient SPI glitches. (`src/radio.cpp`)

- **TX error counter.** `Runtime::tx_errors` counts frames where
  `TXBYTES != 0` after `send()` returns. Reported by `stats`. A steadily
  growing counter indicates a physical-layer problem (interference,
  antenna, supply). (`src/main.cpp`, `src/commands.cpp`)

- **Frame timing resync on overrun.** When `loop()` overruns (e.g. after
  `diag`'s blocking delay), the next frame is scheduled at
  `micros() + kPeriodUs` instead of firing immediately. Prevents burst
  frames after a stall. (`src/main.cpp`)

- **`line too long` serial reply.** The line reader now reports overlong
  lines instead of silently dropping them. The line buffer was increased
  from 32 to 64 bytes to accommodate longer commands. (`src/commands.cpp`)

- **Per-board ID stability.** The TX ID is derived from the ESP32 efuse
  MAC (`ESP.getEfuseMac() >> 16`), so it is stable across reflashes of
  the same board. This was already true in the original sketch; it is
  now documented in `docs/PROTOCOL.md` with the exact derivation.
  (`src/main.cpp`, `docs/PROTOCOL.md`)

- **PlatformIO project file.** `platformio.ini` builds the project with
  the ESP32-C3 Arduino framework, enables all four compiler warning flags
  (`-Wall -Wextra -Wshadow -Wconversion`), and defines the USB CDC on
  boot flag. (`platformio.ini`)

- **`.clang-format` configuration.** Google style, C++17, 80-column,
  2-space indent. Every source file must pass `clang-format --dry-run
  --Werror` before merge. (`.clang-format`, `CONTRIBUTING.md`)

- **Documentation set.** Four new documents under `docs/`:
  - `PROTOCOL.md` — packet layout, hop table, PRNG, CC2500 registers,
    worked example, deviations from MPM.
  - `WIRING.md` — pin map, power, CC2500 module notes, antenna, bench
    testing, troubleshooting.
  - `CALIBRATION.md` — pot calibration workflow, deadband, expo,
    reverse, worked examples, verification.
  - `COMMANDS.md` — full serial command reference with examples and
    error messages.

- **Community files.** `README.md`, `CONTRIBUTING.md`,
  `CODE_OF_CONDUCT.md`, `LICENSE`, `.gitignore`.

### Changed

- **`pseudo` is now seeded from the TX ID at init.** The original sketch
  started `pseudo` at 0. This caused two transmitters powered on
  simultaneously to emit identical sync headers for the first frame,
  which can confuse a receiver trying to distinguish them. Seeding from
  `tx_id[0] | (tx_id[1] << 8)` makes the first frame of each
  transmitter distinct. Documented as a deviation from MPM in
  `docs/PROTOCOL.md`. (`src/protocol.cpp`)

- **`buildPacket` split into helpers.** The monolithic packet builder
  was split into `encodeChannels`, `updatePseudo`, and `appendChecksum`.
  Each is independently verifiable against the MPM reference. The
  overall packet assembly is now readable in 10 lines. (`src/protocol.cpp`)

- **Serial buffer increased from 32 to 64 bytes.** The original buffer
  was too small for some future calibration commands (`calibrate st
  100 1500 2900` is 21 characters plus terminator). The new buffer fits
  the longest documented command with room to spare.
  (`include/config.h`, `src/commands.cpp`)

- **`readStatus` renamed to `readReg`.** The original name was
  misleading: the function reads a register, not a status register. The
  CC2500 has a separate status-register read path that is not exposed
  in this driver. The rename matches the datasheet terminology.
  (`src/radio.cpp`, `include/radio.h`)

- **`stopOutputs` resets the throttle timeout.** The original
  implementation zeroed `cmd_thr` and `cmd_st` but did not update
  `thr_time`. If `x` was issued and then `t 50` arrived within
  `kThrHoldMs` (2 s), the timeout check used the old timestamp and
  fired prematurely. The fix sets `thr_time = millis()` in
  `stopOutputs`. (`src/commands.cpp`)

- **Arming timer resets on serial non-neutral during `ARMING`.** The
  original sketch only checked pot neutrality during arming, so in
  serial mode a `t 50` command during `ARMING` did not reset the timer
  and the transmitter would arm 3 s after boot with throttle commanded
  to 50%. The fix checks the throttle channel value in both modes: in
  serial mode, `cmd_thr` is zeroed at the start of `arm`, so a
  subsequent `t 50` during `ARMING` causes the timer to reset on the
  next frame. (`src/arm.cpp`)

- **Timing resync clamped after `diag`.** `diag` blocks for 17 ms
  (2 ms + 15 ms), which is nearly a full frame period. Without the
  clamp, the next frame would fire immediately after `diag` returned,
  causing a burst. The clamp resyncs `next` to `micros() + kPeriodUs`
  when `loop()` overruns. (`src/main.cpp`)

- **Magic numbers replaced with named constants.** All CC2500 register
  addresses, strobe commands, sync word bytes, and config values are now
  named constants. The original sketch used literal hex values scattered
  through the code. (`src/radio.cpp`, `include/config.h`)

- **Pin numbers moved to `namespace pins`.** All GPIO assignments live in
  `include/config.h` under `namespace pins`. The original sketch defined
  them as file-scope `constexpr int` at the top of `main.ino`.
  (`include/config.h`)

- **Compile-time defaults moved to `namespace cfg`.** All tunable
  constants (`kArmMs`, `kThrHoldMs`, `kCalPrintMs`, `kThrLimitDefault`,
  `kSweepStep`, `kSweepMax`, `kSweepDwellMs`, `kSerialBuf`,
  `kSerialDrain`, `kHealthCheckMs`, `kRfPowerDefault`,
  `kFreqTuneDefault`) live in `include/config.h` under `namespace cfg`.
  (`include/config.h`)

- **`README.md` restructured.** The original README was a single-screen
  overview. The new README has feature list, hardware table, build
  instructions, first-boot output, command summary, documentation index,
  safety section, repository layout, and contribution pointer.

- **`docs/PROTOCOL.md` documents deviations from MPM.** Three deviations
  are documented: the pseudo seeding change, the reserved bytes being
  forced to zero, and the missing bind/telemetry modes. Each deviation
  is explained so a future contributor does not "fix" it back.
  (`docs/PROTOCOL.md`)

### Fixed

- **Arming timer no longer ignores serial throttle during `ARMING`.**
  See the "Changed" entry above. This was a safety bug: the transmitter
  could arm with throttle commanded to 50% in serial mode if the `t`
  command arrived during the 3-second arming window.

- **`next` timing variable is clamped after a blocking `diag` call.**
  See the "Changed" entry above. Without the clamp, the firmware would
  emit a burst of frames after `diag`, which could cause the receiver to
  lose sync.

- **`stopOutputs` no longer leaves a stale timeout timestamp.** See the
  "Changed" entry above. This was a minor bug that could cause a
  spurious `t=0 (timeout)` message.

- **Line reader no longer silently drops overlong lines.** See the
  "Added" entry above. Previously, lines longer than 31 characters
  were silently truncated and the truncated command was executed. Now
  the line is discarded entirely and `line too long` is printed.

- **CC2500 SPI `readReg` name matches behavior.** See the "Changed"
  entry above. The misleading `readStatus` name has been removed. No
  behavioral change.

### Deprecated

Nothing is deprecated in this release. All previous commands remain
supported with the same syntax and behavior.

### Removed

- **File-scope globals from the original sketch.** Specifically:
  `txId`, `hopTab`, `chReplaced`, `pseudo`, `rnd1`, `rnd2`, `channels`,
  `failsafe`, `freqTune`, `sweeping`, `sweepTime`, `state`, `usePots`,
  `armStart`, `thrTime`, `cmdThr`, `cmdSt`, `thrLimit`. Each moved into
  a class member or the `Runtime` struct. No global variables were
  removed from behavior — they all have a new home.

- **`readStatus` function name.** Replaced by `readReg`. No behavioral
  change.

- **The `-100..100` string in the `t` and `s` help text.** The original
  sketch printed a longer help message; the new `help` command prints
  the concise `kCmds[]` table. The full range is still documented in
  `docs/COMMANDS.md`.

### Security

No security issues were addressed in this release. The firmware has no
network interface, no authenticated commands, and no secure storage. The
only "security" property is that the transmitter requires physical access
to the serial port to command any output. This is by design — see
`CONTRIBUTING.md` for the safety-critical review requirements.

### Protocol compatibility

**No wire-format changes.** Every packet emitted by this release is
byte-for-byte identical to the original sketch, with one exception: the
`pseudo` field at `p[28..29]` is seeded differently on the first frame
of a session. The seed difference affects the hop table too, but only
for the first frame. Receivers that work with the original sketch
continue to work with this release without re-binding or re-flashing.

The `pseudo` seed change is documented as a deviation from MPM in
`docs/PROTOCOL.md#deviations-from-mpm`. If you observe a receiver that
fails to bind or drops frames after this change, revert
`Protocol::init()` to set `pseudo_ = 0` and re-verify. This has not been
observed in testing, but the change is called out because it is the only
wire-visible difference between this release and the original sketch.

---

## [0.1.0] — 2024-XX-XX

The initial working sketch. This is the version that came before the
refactor. It was never tagged or released; it existed as a single
`dumborc_tx.ino` file and was shared informally.

### Added

- **DumboRC protocol** over CC2500, ported from
  [DIY-Multiprotocol-TX-Module](https://github.com/pascallanger/DIY-Multiprotocol-TX-Module)
  `RadioLink_cc2500.ino`.

- **CC2500 driver** — SPI communication, register init block, sync word
  `0xBA 0xDC`, FSCTRL0 frequency offset, PATABLE output power.

- **Serial command interface** — `arm`, `disarm`, `x`, `t`, `s`, `limit`,
  `pot`, `serial`, `diag`, `freq`, `sweep`, `stopsweep`, `power`.

- **Potentiometer input** — three ADC channels, linear map to channel
  units `170..1876`, 4-sample averaging.

- **Arming sequence** — 3-second neutral throttle timer, LED blink while
  not armed.

- **Throttle timeout** — serial throttle returns to neutral after 2 s
  with no new `t` command.

- **Throttle clamp** — `limit` command caps serial throttle to ±n%.

- **Frequency sweep** — `sweep` command steps FSCTRL0 from -100 to +100
  in increments of 10, dwelling 3 s per step.

- **One-frame diagnostic** — `diag` command sends one frame and reports
  MARCSTATE, TXBYTES, TE/RE pin states, and current frequency.

- **Per-board TX ID** — derived from ESP32 efuse MAC, stable across
  reflashes.

### Known limitations

These were true in 0.1.0 and remain true in the unreleased version above
unless noted:

- **Calibration is not persistent.** `Axis` values are compiled into the
  firmware; changing them requires a rebuild and reflash. See
  `docs/CALIBRATION.md#limitations`.

- **No bind mode.** The receiver must already be bound to a DumboRC
  transmitter, or use a receiver that binds on power-up regardless of
  ID. See `docs/PROTOCOL.md#deviations-from-mpm`.

- **No telemetry readback.** The header byte `p[1] = 0x01` means "no
  telemetry request". The firmware does not read RSSI or any other
  telemetry from the CC2500.

- **No sub-trim or dual-rate.** `mid_mv` is the mechanical center; there
  is no way to trim it without editing the source. `expo` shapes the
  curve but does not change endpoints.

- **No per-channel `limit` in pot mode.** `thr_limit` only applies to
  serial throttle commands.

- **No deadband smoothing.** The deadband edge is a hard discontinuity.
  This is visible on an oscilloscope and occasionally noticeable to a
  pilot when leaving neutral.

- **No NVS persistence.** Nothing is saved across reboots except the TX
  ID (which is derived from the MAC, not stored).

- **`diag` blocks for 17 ms.** It stalls one RF frame. Do not use while
  flying.

- **Only tested on ESP32-C3 Super Mini + CC2500 PA/LNA module.** Other
  boards may work but are not verified.

### Deviations from MPM

Three deviations were introduced in 0.1.0 and remain in the unreleased
version:

1. **`pseudo` seeded from TX ID.** MPM starts at 0. This firmware seeds
   from `tx_id[0] | (tx_id[1] << 8)`. This is the only wire-visible
   difference between this firmware and the MPM reference for the first
   frame of a session.

2. **Reserved bytes forced to zero.** `p[30..31]` are always
   `0x00 0x00`. The MPM reference leaves them as zero in the base
   version. No behavioral difference in practice.

3. **No telemetry, no bind.** MPM has telemetry request bits and bind
   mode. This firmware does not implement either.

All three are documented in `docs/PROTOCOL.md#deviations-from-mpm`.

---

## Pre-release history

Before 0.1.0, the firmware was a single `dumborc_tx.ino` file shared
informally. There are no tagged commits, no changelog entries, and no
version numbers. The 0.1.0 section above is a reconstruction of what
that file contained, based on the code review and refactor that
produced the current repository.

If you have an older `.ino` file and want to know what changed, the
"Changed" section under `[Unreleased]` lists every difference between
the original sketch and the current source.

---

## Versioning policy

This project follows [Semantic Versioning](https://semver.org/) with
the following specifics:

### MAJOR

Incremented for **incompatible** changes:

- **Wire-format changes** — any change to the packet layout, channel
  encoding, hop table construction, PRNG recurrence, or CC2500 register
  init block. A wire-format break means every receiver in the field must
  be re-bound or re-flashed.
- **Command syntax changes** — removing a command or changing its
  argument format. (Adding a command or a new optional argument is
  MINOR.)
- **Config format changes** — changing the `Axis` struct layout or the
  `cfg` namespace in a way that breaks existing `#include` users.
  (This firmware is not a library, so this is rarely relevant.)

### MINOR

Incremented for **backward-compatible** changes:

- **New commands** — adding a command to `kCmds[]`.
- **New features** — deadband, expo, sub-trim, dual-rate, NVS
  persistence, telemetry, bind.
- **New config fields** — adding a field to `Axis` with a sensible
  default.
- **New documentation** — a new `docs/*.md` file.

### PATCH

Incremented for **backward-compatible bug fixes**:

- **Fixes to existing behavior** that do not change the wire format or
  the command syntax.
- **Documentation corrections.**
- **Build fixes.**

### Pre-release

Pre-release versions use `-alpha.N`, `-beta.N`, or `-rc.N` suffixes:

- `1.0.0-alpha.1` — first alpha of 1.0.0
- `1.0.0-beta.1` — first beta
- `1.0.0-rc.1` — first release candidate

Pre-release versions are not recommended for use with a live model. They
may have unverified changes.

---

## Change categories

The changelog uses these categories, in this order:

| Category | Purpose |
|---|---|
| **Added** | New features, commands, config fields |
| **Changed** | Changes to existing behavior |
| **Deprecated** | Features marked for removal |
| **Removed** | Features removed in this release |
| **Fixed** | Bug fixes |
| **Security** | Security-relevant changes |
| **Protocol compatibility** | Wire-format impact (only present when relevant) |

The **Protocol compatibility** category is not part of the standard Keep
a Changelog format. It is added here because wire-format changes are the
highest-risk category for this project and deserve their own section.
Every release that changes the wire format must include this section
with a clear statement of the impact.

---

## Links

The `[Unreleased]` section compares against the most recent release. For
version sections, link to the diff:

- **Unreleased:** `https://github.com/<user>/dumborc-tx/compare/v0.1.0...HEAD`
- **0.1.0:** `https://github.com/<user>/dumborc-tx/releases/tag/v0.1.0`

When the repository is first pushed to GitHub, replace `<user>` with the
actual GitHub username. The links at the bottom of this file follow this
pattern:

```markdown
[Unreleased]: https://github.com/<user>/dumborc-tx/compare/v0.1.0...HEAD
[0.1.0]: https://github.com/<user>/dumborc-tx/releases/tag/v0.1.0
```

Until the repository is published, these links are placeholders. Do not
commit the placeholders — replace `<user>` before pushing.

---

## References

- [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) — the format
  specification
- [Semantic Versioning](https://semver.org/) — the versioning
  specification
- [Conventional Commits](https://www.conventionalcommits.org/) — commit
  message format (used for commit subjects, not for changelog entries)
- [CONTRIBUTING.md](CONTRIBUTING.md#release-process) — release process
- [docs/PROTOCOL.md](docs/PROTOCOL.md#deviations-from-mpm) — deviations
  from MPM, referenced in the 0.1.0 section
- [docs/CALIBRATION.md](docs/CALIBRATION.md#limitations) — known
  limitations, referenced in the 0.1.0 section