# Contributing

Thanks for considering a contribution to `dumborc-tx`. This document explains
how to propose changes, the coding standards the project follows, and the
checklist a pull request must pass before it can be merged.

The project is small and focused. The process is lightweight — there is no
CLA, no formal review board, and no release cadence. But a few rules exist
because this firmware **drives a real radio transmitter**, and mistakes can
damage hardware or cause a model to crash. The rules are here to prevent that.

---

## Table of contents

- [Before you start](#before-you-start)
- [Ways to contribute](#ways-to-contribute)
- [Development setup](#development-setup)
- [Coding standards](#coding-standards)
- [Protocol changes](#protocol-changes)
- [Safety-critical code](#safety-critical-code)
- [Commit messages](#commit-messages)
- [Branching and pull requests](#branching-and-pull-requests)
- [Testing](#testing)
- [Documentation](#documentation)
- [Release process](#release-process)
- [Reporting bugs](#reporting-bugs)
- [Requesting features](#requesting-features)
- [Code of conduct](#code-of-conduct)
- [License](#license)
- [References](#references)

---

## Before you start

### Check for existing work

- Search [open issues](../../issues) and [closed issues](../../issues?q=is%3Aissue+is%3Aclosed)
  for your topic. Someone may already have proposed or rejected it.
- Search [pull requests](../../pulls) for work in progress.
- If you are unsure whether a change is wanted, **open an issue first** and
  describe what you want to do and why. It is much easier to discuss a design
  in an issue than to reject a 500-line pull request.

### Understand the constraints

Three constraints shape almost every decision in this codebase:

1. **Wire format compatibility.** The firmware must speak the exact DumboRC
   protocol used by the MPM `RadioLink_cc2500.ino` reference. Receivers
   already bound to a DumboRC TX expect that format. Changes that break the
   wire format will break existing receivers.

2. **The RF loop is timing-critical.** The firmware sends one frame every
   19,900 µs. Any code that runs in `loop()` between frames competes with
   that budget. Blocking calls (`delay`, `while` loops that wait for events,
   slow serial I/O) will cause frame drops and can cause the receiver to
   enter failsafe.

3. **This is a transmitter.** A bug in the arming sequence, throttle
   handling, or failsafe logic can command a real model to move. Safety
   interlocks exist for a reason and must not be weakened without very good
   justification.

If your change touches any of these three areas, expect closer review and be
prepared to justify the change in detail.

---

## Ways to contribute

| Type | How |
|---|---|
| **Bug report** | Open an issue with the bug template. Include board, module, firmware commit, and `status`/`diag` output. |
| **Feature request** | Open an issue describing the use case. Wait for a maintainer to agree before coding. |
| **Documentation fix** | Pull request directly. Typos, clarifications, and missing examples are always welcome. |
| **Bug fix** | Pull request directly, but link to the issue if one exists. |
| **New feature** | Issue first, then PR after agreement. |
| **Protocol change** | Issue first, then PR. Must be cross-checked against the MPM reference. |
| **Hardware variant support** | Issue first. Include module pinout and register dump if possible. |

---

## Development setup

### Required tools

| Tool | Version | Purpose |
|---|---|---|
| [PlatformIO](https://platformio.org/) | Latest | Build, flash, serial monitor |
| [clang-format](https://clang.llvm.org/docs/ClangFormat.html) | ≥ 14 | Formatting |
| [git](https://git-scm.com/) | Latest | Version control |

Optional:

| Tool | Purpose |
|---|---|
| [clang-tidy](https://clang.llvm.org/extra/clang-tidy/) | Static analysis |
| [cppcheck](https://cppcheck.sourceforge.io/) | Additional static analysis |

### Clone and build

```bash
git clone https://github.com/<your-username>/dumborc-tx.git
cd dumborc-tx
pio run                    # build only
pio run -t upload          # build and flash
pio device monitor         # open serial monitor at 115200
```

The project has **no external library dependencies**. It uses only the
Arduino core for ESP32-C3, which PlatformIO installs automatically.

### Hardware

To test changes on real hardware you need:

- ESP32-C3 Super Mini (or ESP32C3 Dev Module equivalent)
- CC2500 PA/LNA module with `TE`/`RE` enable pins
- 2.4 GHz antenna **or** 50 Ω dummy load
- USB-C cable
- Optional: 3 × 10 kΩ linear pots (for pot-mode testing)

See [docs/WIRING.md](docs/WIRING.md) for the pin map.

### First build

After cloning, run:

```bash
pio run
```

The build should complete without errors. If it does not, check:

- PlatformIO is installed and up to date.
- The `esp32c3` platform is installed (`pio pkg install -p espressif32`).
- The build output shows `RAM:` and `Flash:` sizes within the ESP32-C3 limits.

The project enables these build flags in `platformio.ini`:

```
-Wall -Wextra -Wshadow -Wconversion
```

**All four must pass with zero warnings.** If your change introduces a
warning, fix it before submitting the PR. Warnings are treated as errors in
spirit — they will block merge.

### Running clang-format

The repository ships a `.clang-format` file. Format your changes with:

```bash
clang-format -i src/*.cpp include/*.h
```

Then verify:

```bash
clang-format --dry-run --Werror src/*.cpp include/*.h
```

If this fails, run `clang-format -i` again and commit the result.

### Optional: pre-commit hook

Add a git hook to format automatically:

```bash
cat > .git/hooks/pre-commit <<'EOF'
#!/bin/sh
clang-format -i src/*.cpp include/*.h
git add src/*.cpp include/*.h
EOF
chmod +x .git/hooks/pre-commit
```

This is convenient but not required. Do not commit the hook itself — it is
local configuration.

---

## Coding standards

The project follows **Google C++ Style** with the deviations listed below.
The `.clang-format` file is authoritative; this section explains the *why*.

### Language version

- **C++17**, no exceptions, no RTTI.
- No `std::string`, `std::vector`, or other STL containers in the firmware.
  They allocate from the heap, which fragments and can cause unpredictable
  behavior on the ESP32-C3. Use fixed-size arrays and C strings.
- No `new` or `delete`. The entire firmware uses static storage.
- No `try`/`catch`. Exceptions are disabled by the Arduino core.

### Naming

| Kind | Convention | Example |
|---|---|---|
| Constants, `constexpr` | `kCamelCase` | `kChMin`, `kArmMs` |
| Types (class, struct, enum) | `CamelCase` | `Protocol`, `ArmState` |
| Functions | `camelCase` | `readAxis`, `buildPacket` |
| Local variables | `snake_case` | `freq_tune_`, `cmd_thr` |
| Member variables | `snake_case_` | `freq_tune_`, `arm_start_` |
| Global (avoid) | `kCamelCase` | — |
| Enum values | `kCamelCase` | `kDisarmed`, `kArming` |
| Macros (avoid) | `UPPER_SNAKE` | — |
| Namespaces | `snake_case` | `pins`, `cfg` |

Note the trailing underscore for **member variables**. This is not Google
style — Google uses trailing underscore only for `private` members, and only
sometimes. This project uses trailing underscore for **all** member variables
(public and private) to make them visually distinct from locals.

### File organization

```
include/
  config.h          pin map, compile-time defaults
  protocol.h        protocol class
  radio.h           CC2500 driver class
  inputs.h          Axis struct, Inputs class
  arm.h             ArmState class
  commands.h        Runtime struct, command API

src/
  main.cpp          setup, loop, wiring
  protocol.cpp      protocol implementation
  radio.cpp         radio implementation
  inputs.cpp        input implementation
  arm.cpp           arming implementation
  commands.cpp      command implementation
```

Rules:

- **One class per file pair** (`.h` + `.cpp`). A small `struct` may share a
  file with its owning class (e.g. `Axis` in `inputs.h`).
- **`.h` files contain declarations only.** No function bodies except trivial
  inline accessors and `constexpr` constants.
- **`.cpp` files include their own header first**, then system headers, then
  project headers. The order is enforced by `.clang-format`'s
  `IncludeBlocks: Regroup`.
- **No `#include` of unrelated headers.** If `inputs.cpp` needs `Protocol`,
  include `protocol.h`. Do not rely on `main.cpp`'s includes to pull it in
  transitively.

### Header guards

Use `#pragma once`, not `#ifndef`/`#define` guards. All compilers the ESP32-C3
toolchain uses support `#pragma once`, and it is less error-prone.

### Includes

```cpp
// 1. Own header
#include "protocol.h"

// 2. System / Arduino headers
#include <Arduino.h>
#include <cstring>

// 3. Project headers
#include "config.h"
#include "radio.h"
```

Keep includes minimal. If you can forward-declare (`class Radio;`) instead of
including, do so in the header. Include in the `.cpp` where the full definition
is needed.

### Const correctness

- **Parameters** that are not modified: `const T&` for objects, `T` for
  scalars.
- **Member functions** that do not modify state: `const`.
- **Pointers to read-only data**: `const T*`.

Example:

```cpp
const uint8_t *txId() const { return tx_id_; }
```

Both the return type (`const uint8_t *`) and the member function (`const`)
are const.

### Integer types

Use explicit-width types for anything that touches the protocol, radio, or
hardware registers:

| Type | Use |
|---|---|
| `uint8_t` | Register values, byte arrays, channel < 256 |
| `uint16_t` | Channel values, packet fields |
| `uint32_t` | Time, PRNG state, counters |
| `int` | Loop indices, small counts, ADC values |
| `long` | `millis()` arithmetic, ADC averaging |
| `size_t` | Array lengths, `memcpy` sizes |

Avoid `int` for values that go into the packet — use `uint16_t` explicitly.
Avoid `unsigned long` — use `uint32_t`.

### No globals in new code

The original sketch had 20+ globals. The refactor moved them into classes:

- `Protocol` owns `tx_id_`, `hop_tab_`, `pseudo_`, etc.
- `Radio` owns `freq_tune_`, `power_`.
- `Inputs` owns the three `Axis` instances.
- `ArmState` owns `state_`, `arm_start_`.
- `Runtime` owns the command-layer state (`cmd_thr`, `cmd_st`, etc.).

**New code must not introduce new globals.** Pass state through classes or
through the `Runtime` struct. If you find yourself reaching for a global,
the design is probably wrong — consider whether the state belongs to an
existing class, or whether a new class is needed.

The only globals in the current codebase are:

- `proto`, `radio`, `inputs`, `arm`, `rt` in `main.cpp` (file-scope
  instances; these are effectively singletons).
- `last_cal_print` in `main.cpp` (static timing state).
- `kCmds[]` in `commands.cpp` (const table).

Everything else lives in a class member. Follow the same pattern.

### No `delay()` in the RF loop

`delay()` blocks the CPU. In `loop()`, the RF loop runs every 19,900 µs; a
`delay()` longer than a few hundred microseconds will cause the frame to be
late. The firmware tolerates this once (the timing resync clamps `next` to
`micros() + kPeriodUs`), but doing it every frame will cause the receiver to
lose sync.

**Allowed uses of `delay()`:**

- In `setup()`, before `loop()` starts: `delay(1500)` for USB enumeration,
  `delay(2)` after `SRES`, `delay(1000)` in the `CC2500 not found` retry loop.
- In `diag`, which is explicitly a blocking diagnostic. The doc notes it
  stalls one frame.

**Not allowed uses of `delay()`:**

- In any command handler that runs in `loop()` (except `diag`).
- In `Inputs::readAxis`.
- In `Protocol::buildPacket`.
- In `Radio::send`.
- In `ArmState::update`.

If you need to wait for a hardware event, use a state machine with `millis()`
or `micros()`, not `delay()`.

### No blocking serial I/O

`Serial.read()` is fine. `Serial.readStringUntil()` and `Serial.readBytes()`
are not — they block until the requested bytes arrive or a timeout expires.
Use `Serial.available()` and read one byte at a time, as `readSerial()`
does.

`Serial.print()` and `Serial.printf()` are fine. With `setTxTimeoutMs(0)`,
they return immediately if the host is not reading. They do not block.

### Magic numbers must be named

Every numeric literal that appears in more than one place, or whose meaning
is not obvious from context, must be a named constant:

```cpp
// Bad
if (millis() - start > 3000) { ... }

// Good
constexpr uint32_t kArmMs = 3000;
if (millis() - start > kArmMs) { ... }
```

Constants belong in:

- `config.h` (`namespace cfg`) for user-tunable values.
- The owning class (`static constexpr` members) for internal values.
- `namespace pins` in `config.h` for pin numbers.

### Comments

Comments explain **why**, not **what**. The code says what it does.

```cpp
// Bad — restates the code
mv = mv / 4;  // divide by 4

// Good — explains the reason
mv /= 4;  // 4-sample average reduces ADC noise; single readings are ±10 mV
```

Comments that reference external facts are valuable:

```cpp
// ch_replaced_ == 16 means "no replacement" per protocol; overwriting slot 16
// is intentional and matches MPM behavior.
hop_tab_[ch_replaced_] = 12 * 16 + inc;
```

Comments that describe workarounds for specific hardware:

```cpp
// The default CDC TX timeout is 50 ms. If the host stops reading (port
// closed, host hung), writes block for 50 ms each, which stalls the RF
// loop. Setting timeout to 0 makes writes non-blocking.
Serial.setTxTimeoutMs(0);
```

### Error handling

There is no exception handling. Functions that can fail return `bool`:

```cpp
bool Radio::init();         // false if CC2500 not found
bool Radio::setPower(uint8_t p);  // false if p is not a valid PATABLE
```

Callers check the return value:

```cpp
if (!rt.radio->setPower(pw)) Serial.println("power: 50 97 6E 7F");
```

Functions that cannot fail return `void`:

```cpp
void Radio::setFreq(int f);   // clamps internally, always succeeds
```

### Function length

Prefer short functions. The existing code has some functions over 30 lines
(`Inputs::readAxis` is 25 lines, `cmdThr` is 10 lines), but the two longest
(`cmdDiag` and `cmdStatus`) are each ~15 lines. The rule of thumb:

- **Under 30 lines** — fine.
- **30–50 lines** — consider splitting.
- **Over 50 lines** — split unless there is a compelling reason.

Splitting is not always possible without more code. For example,
`Radio::init` is 18 lines and does several distinct things, but splitting it
into `reset`, `checkVersion`, `configure` would add call overhead and
indirection for minimal benefit. Use judgment.

### No dead code

Remove commented-out code before submitting. If you need to remember
something for later, open an issue or add a `// TODO:` with a description.

The codebase currently has no dead code. Keep it that way.

### TODOs

`// TODO:` comments are allowed but should be:

- **Specific** — "TODO: add NVS persistence for Axis config" is fine,
  "TODO: fix this" is not.
- **Actionable** — someone should be able to pick up the TODO without asking
  what it means.
- **Tracked** — if the TODO is important, open an issue and reference it.

The codebase currently has no TODOs. If you add one, consider opening an
issue instead.

---

## Protocol changes

Changes to the wire format are the highest-risk type of contribution. A
mistake here can make the firmware incompatible with every receiver in the
field.

### Before you change anything

Read [docs/PROTOCOL.md](docs/PROTOCOL.md) in full. It documents the exact
packet layout, hop table construction, PRNG, and CC2500 register set as
implemented.

Then read the MPM reference:
[`RadioLink_cc2500.ino`](https://github.com/pascallanger/DIY-Multiprotocol-TX-Module/blob/master/RadioLink_cc2500.ino)
(if it exists; if the file has moved, search the MPM repo for `RadioLink`).

### What counts as a protocol change

Any of these requires a protocol PR (with the review it entails):

- Changing `p[0]` (length), `p[1]` (header), or `p[2..5]` (TX ID layout).
- Changing the channel encoding (11-bit packing, index order, failsafe
  placement).
- Changing the pseudo PRNG recurrence or the modulus.
- Changing the hop table construction (initial fill, shuffle seeds, the
  `inc == 9 → 6` fixup, the replacement slot write).
- Changing `kChMin`, `kChMid`, `kChMax`, or `kPeriodUs`.
- Changing the CC2500 init register block or sync word.
- Changing the FSCTRL0, PATABLE, or CHANNR handling.

### Protocol PR requirements

A protocol PR must include:

1. **A reference.** Where does the change come from? A commit in the MPM
   repo, a datasheet, an analysis of a captured packet? "I changed it and
   it works" is not sufficient.

2. **A worked example.** If the change affects the packet bytes, include an
   example packet before and after the change, with concrete input values
   and expected output bytes. See [docs/PROTOCOL.md](docs/PROTOCOL.md#worked-example)
   for the format.

3. **Verification.** State how you verified the change:
   - Bound to a real receiver? Which model?
   - Decoded with a logic analyzer or SDR?
   - Compared against the MPM reference byte-for-byte?

4. **Documentation update.** Update `docs/PROTOCOL.md` and, if applicable,
   the [Deviations from MPM](docs/PROTOCOL.md#deviations-from-mpm) section.
   A protocol change that is not documented is a protocol change that will
   be reverted by the next contributor.

5. **CHANGELOG entry.** Under `## Unreleased`, in a `### Changed` or
   `### Fixed` block, with a clear statement of the wire-format impact.

### Deviations from MPM

The firmware currently deviates from MPM in three places (documented in
[PROTOCOL.md](docs/PROTOCOL.md#deviations-from-mpm)):

- `pseudo` is seeded from the TX ID, not 0.
- `p[30..31]` are forced to zero.
- No telemetry, no bind mode.

Adding a new deviation is allowed but must be justified in the PR body. The
justification should explain:

- What problem the deviation solves.
- Why the MPM reference is not sufficient.
- Whether the deviation is compatible with MPM receivers.

Deviations that break compatibility must be called out loudly. A receiver
that works with the current firmware must continue to work after the change
unless the PR explicitly states a compatibility break.

---

## Safety-critical code

Parts of the firmware are safety-critical. A bug here can cause a model to
move when it should not. These areas require extra care in review and testing.

### Arming sequence

`ArmState::start`, `ArmState::update`, and the `arm`/`disarm` commands.
Rules:

- **Neutral throttle must be required.** Do not weaken the `±40` band or the
  `kArmMs` timer without a very good reason. If you change the band, update
  [CALIBRATION.md](docs/CALIBRATION.md#calibration-and-arming) with the new
  tolerance calculation.
- **Disarming must be immediate.** `disarm` sets state to `kDisarmed`
  synchronously. On the next frame, throttle is forced to `kChMid`. Do not
  add a "disarm delay" or "soft disarm" without discussion.
- **Mode switch must disarm.** `pot` and `serial` both call `disarm()`. This
  prevents a throttle jump when switching input source. Do not remove this.

### Throttle handling

`cmdThr`, `updateChannels`, and the timeout logic.

- **Throttle must be gated by arming.** `proto.channels[1] = arm.armed() ? th
  : kChMid`. Do not change this without discussion.
- **Serial throttle must time out.** `cfg::kThrHoldMs = 2000`. If you change
  it, update [COMMANDS.md](docs/COMMANDS.md#t).
- **`limit` must clamp both new and existing values.** `cmdLimit` clamps
  `cmd_thr` after setting `thr_limit`. Do not remove the re-clamp.

### Failsafe

`Protocol::kFailsafe[8]` is the failsafe channel block. All eight values are
`kChMid` in the current firmware.

- **Do not change failsafe values without discussion.** They are sent as
  channels 8–15 of every packet. Receivers interpret them differently; a
  change here can break failsafe on some receivers.
- **If you add failsafe support, document it.** The current firmware does not
  implement any failsafe logic beyond the constant block. A future feature
  that sets non-default failsafe values needs a doc section and a
  compatibility note.

### Frequency and power

`freq`, `sweep`, `power` commands.

- **These change the RF link while transmitting.** `diag` sends a real
  frame, `freq` and `power` change the radio parameters. Do not make these
  commands auto-run or conditional.
- **Power values must be validated.** `Radio::setPower` accepts only
  `0x50`, `0x97`, `0x6E`, `0x7F`. Do not accept arbitrary values without
  checking the CC2500 datasheet.

### Review requirements

Safety-critical changes require:

- **Two approvals** — one from a maintainer, one from any contributor who
  has tested the change on real hardware.
- **Test evidence** — show that the change was tested. "It compiles" is not
  enough for safety-critical code.
- **CHANGELOG entry under `### Fixed` or `### Changed`**, not under
  `### Added`.

---

## Commit messages

The project uses [Conventional Commits](https://www.conventionalcommits.org/).
This is not enforced by a hook, but it is enforced by review.

### Format

```
<type>(<scope>): <subject>

<body>

<footer>
```

### Types

| Type | Use |
|---|---|
| `feat` | New feature |
| `fix` | Bug fix |
| `docs` | Documentation only |
| `refactor` | Code restructure, no behavior change |
| `perf` | Performance improvement |
| `test` | Tests only |
| `chore` | Build, tooling, dependencies |
| `style` | Formatting only |
| `build` | Build system changes |

### Scopes

Scopes are optional but encouraged. Common scopes:

| Scope | Area |
|---|---|
| `arm` | Arming state machine |
| `protocol` | Packet format, hop table |
| `radio` | CC2500 driver |
| `inputs` | Potentiometer handling |
| `commands` | Serial command interface |
| `config` | `config.h` |
| `docs` | Documentation |

### Subject line

- **Imperative mood** — "add", "fix", "remove", not "adds", "fixed",
  "removed".
- **No trailing period.**
- **Under 72 characters.**
- **Lowercase after the type** — `feat(arm): add neutral band`, not
  `feat(arm): Add neutral band`.

### Body

Explain **why**, not **what**. The diff shows what changed. The body should
answer:

- Why was the change necessary?
- What alternatives were considered?
- What are the risks or trade-offs?

Example:

```
fix(arm): restart timer on serial non-neutral

The arming timer previously only reset when the pot was non-neutral in
pot mode. In serial mode, a `t 50` command during ARMING did not reset
the timer, so the transmitter would arm 3 s after boot even if throttle
was commanded to 50%.

The fix checks the throttle channel value in both modes. For serial mode,
`cmd_thr` is zeroed at the start of `arm`, so a subsequent `t 50` during
ARMING will cause the timer to reset on the next frame.

Tested on ESP32-C3 Super Mini with CC2500 module. Verified that
`arm` followed by `t 50` no longer arms; verified that `arm` with
throttle at center still arms after 3 s.
```

### Footer

Reference issues and breaking changes:

```
Closes #42
Fixes #17
See also #23

BREAKING CHANGE: the wire format changed. Receivers must be reflashed.
```

`BREAKING CHANGE` in the footer triggers a major version bump in the
release process.

---

## Branching and pull requests

### Branches

Use feature branches off `main`:

```bash
git checkout -b feat/arm-neutral-band
git checkout -b fix/radio-reinit
git checkout -b docs/protocol-worked-example
```

Branch names follow the same `<type>/<short-description>` pattern as commit
messages.

### Pull requests

A pull request should:

- **Have a clear title** — same format as commit subject.
- **Have a description** that answers:
  - What does this change?
  - Why is the change necessary?
  - How was it tested?
  - What are the risks?
- **Be focused** — one logical change per PR. If you find yourself writing
  "and also" in the description, split the PR.
- **Pass CI** — the GitHub Actions workflow runs build and clang-format
  checks. CI must pass before merge.
- **Have a CHANGELOG entry** — under `## Unreleased`, in the appropriate
  section.
- **Have documentation updates** — if behavior changed, the relevant
  `docs/*.md` file must be updated in the same PR.

### Review process

1. **CI passes** — the automated checks are the first gate.
2. **Maintainer review** — a maintainer reviews the code for style, safety,
   and correctness.
3. **Hardware testing** — for changes that affect the RF loop, arming, or
   commands, the reviewer may ask for evidence of hardware testing.
4. **Merge** — squash-merge to `main`, with the PR description as the
   commit body.

### What gets a PR rejected

- **Builds with warnings** — `-Wall -Wextra -Wshadow -Wconversion` must pass
  clean.
- **Formatting issues** — `clang-format --dry-run --Werror` must pass.
- **No CHANGELOG entry** — a PR without a CHANGELOG entry is incomplete.
- **No documentation update** — behavior changes must be documented.
- **Multiple unrelated changes** — split the PR.
- **Weak safety justification** — changes to safety-critical code without a
  clear reason.
- **Protocol changes without reference** — the wire format is not a sandbox.

### Review turnaround

This is a volunteer project. Review time varies. If your PR is idle for more
than a week, feel free to ping in the comments. Do not bump more than once
per week.

---

## Testing

### Required tests

The project has no automated test suite (it is firmware for a specific
hardware target). The "tests" are manual, run on real hardware, and
documented in the PR.

Every PR must include a **testing checklist** in the description:

```markdown
## Testing

Tested on:
- ESP32-C3 Super Mini, rev A
- CC2500 PA/LNA module (blue PCB, TE/RE pins present)
- 2.4 GHz SMA dipole antenna

Checklist:
- [ ] `pio run` succeeds without warnings
- [ ] Firmware boots and prints `CC2500 PARTNUM=80 VERSION=04`
- [ ] `help` lists all commands
- [ ] `status` returns expected fields
- [ ] `diag` returns `during=13 after=01 txbytes=0 TE=1 RE=0`
- [ ] `arm` → `ARMED` after 3 s
- [ ] `t 25` → `t=25`, throttle responds on receiver
- [ ] `x` → throttle zeroes on receiver
- [ ] `disarm` → throttle zeroes, LED blinks
- [ ] `pot` → mV print appears every 500 ms
- [ ] Pot calibration matches `docs/CALIBRATION.md` worked examples
```

The checklist should be **filled in**, not just listed. "Tested" means you
ran it and observed the expected result.

### Bench testing

If you do not have a receiver to test against, you can still verify the RF
side:

- **`diag`** — confirms the CC2500 is transmitting. Expected output:
  `during=13 after=01 txbytes=0 TE=1 RE=0 freq=0`.
- **`stats`** — confirms frames are being sent. `frames` should increase at
  ~50/second. `tx_errors` should stay near 0.
- **`freq` / `sweep` / `stopsweep`** — exercise the frequency tuning path.
- **`power`** — exercise the PATABLE path. Verify the module draws more
  current at `power 7F` than at `power 50` if you have a USB power meter.

If you have a **logic analyzer** or **SDR**, capture a packet and decode it
against [PROTOCOL.md](docs/PROTOCOL.md). The worked example in that document
gives you concrete expected bytes.

### Hardware matrix

If possible, test on more than one hardware configuration:

| Board | Module | Notes |
|---|---|---|
| ESP32-C3 Super Mini | CC2500 PA/LNA (blue PCB) | Reference hardware |
| ESP32-C3 Super Mini | CC2500 PA/LNA (black PCB) | Different module variant |
| ESP32C3 Dev Module | CC2500 PA/LNA | Different board |

If your change is board-specific, document it in the PR. If it works on the
reference hardware but not on another board, that is useful information.

### Regression testing

For changes to safety-critical code (arming, throttle, failsafe), run the
full checklist on at least two separate boots:

1. **Cold boot** — disconnect USB, reconnect, wait for arming.
2. **Warm restart** — press reset, wait for arming.

Confirm that both paths behave identically. Arming bugs often manifest only
on cold boot (uninitialized state) or only on warm restart (stale state from
the previous run).

---

## Documentation

### What must be documented

Any change that affects user-visible behavior must update:

| Change type | Document to update |
|---|---|
| New command | `docs/COMMANDS.md` |
| Command behavior change | `docs/COMMANDS.md` |
| Error message change | `docs/COMMANDS.md` |
| New pin | `docs/WIRING.md`, `include/config.h` |
| Calibration change | `docs/CALIBRATION.md` |
| Protocol change | `docs/PROTOCOL.md` |
| New safety interlock | `README.md` (Safety section) |
| Build change | `README.md` (Build section) |
| Dependency added | `README.md` (Build section), `platformio.ini` |

### Documentation style

The docs follow these conventions:

- **Markdown** with `#` for titles, `##` for sections, `###` for subsections.
- **ATX-style headers** — `# Heading`, not `Heading\n=======`.
- **Fenced code blocks** with language tags:
  ` ```cpp `, ` ```bash `, ` ```markdown `.
- **Tables** for structured data. Do not use ASCII art for tables unless the
  table is genuinely a diagram (e.g. the wiring schematic in `WIRING.md`).
- **One sentence per line** is not required, but is welcome in long
  paragraphs — it makes diffs cleaner.
- **No trailing whitespace** on lines. `clang-format` does not run on
  Markdown, so check manually.
- **Cross-references** — use relative links:
  `[PROTOCOL.md](PROTOCOL.md)` for same-directory, `[src/radio.cpp](../src/radio.cpp)`
  for parent.

### "Why" over "what"

Documentation should explain why, not just what. Compare:

```markdown
<!-- Bad -->
The arming timeout is 3000 ms.

<!-- Good -->
The arming timeout is 3000 ms. This gives the pilot enough time to
confirm the stick position after the boot banner appears, but short
enough that a forgotten arm sequence is not a hazard.
```

The bad version restates the code. The good version explains the reasoning
and gives the reader something they cannot get by reading the source.

### Test vectors

If you add or change a test vector (a worked example with concrete values),
put it in the relevant doc **and** in a comment near the code that implements
it. This makes it easy to verify both the doc and the code against each
other.

Current test vectors:

- [PROTOCOL.md](docs/PROTOCOL.md#worked-example) — packet assembly with TX
  ID `A1 B2 C3 D4`, pseudo `0x2BED`, `ch_replaced=4`.
- [CALIBRATION.md](docs/CALIBRATION.md#worked-examples) — six input mV values
  with expected channel outputs.

If you change the code that produces these values, update the docs in the
same PR.

### Spell-check

Run a spell checker on Markdown files before submitting. The docs use
American English ("color", "calibrate", "behavior"). Exception: proper
nouns and technical terms (e.g. "metre" is not used; "meter" is).

Common typos to avoid:

- "recieve" → "receive"
- "seperate" → "separate"
- "occured" → "occurred"
- "definately" → "definitely"
- "calender" → "calendar"

---

## Release process

The project uses [Semantic Versioning](https://semver.org/):

- **MAJOR** — incompatible API or wire-format changes.
- **MINOR** — backward-compatible features.
- **PATCH** — backward-compatible bug fixes.

### Version bump

Versions are tracked in `CHANGELOG.md`. There is no `VERSION` file; the
version is determined by the most recent `## [x.y.z]` section in the
changelog.

To prepare a release:

1. **Move `## Unreleased` entries** to a new `## [x.y.z] — YYYY-MM-DD`
   section.
2. **Add a blank `## Unreleased`** section at the top.
3. **Update the links** at the bottom of `CHANGELOG.md` to reflect the new
   tag.
4. **Tag the release** in git:
   ```bash
   git tag -a vx.y.z -m "Release x.y.z"
   git push --tags
   ```
5. **Create a GitHub release** with the changelog section as the body.

### Wire-format compatibility

If a release changes the wire format, the release notes must say so:

```markdown
## [1.0.0] — 2025-01-15

### Changed
- **Wire format:** packet header now uses bit 1 for telemetry request.
  Receivers bound to previous versions will not interoperate. Rebind or
  reflash receivers before using this version.
```

This is not optional. Receivers in the field cannot be updated by the TX;
a wire-format break means every receiver must be re-bound.

### Deprecation

Deprecated features are marked in documentation with `**Deprecated**` and a
note pointing to the replacement. They are removed in the next major version.
There is currently no deprecated functionality.

---

## Reporting bugs

### Before reporting

- **Search existing issues.** The bug may already be reported.
- **Check the docs.** The behavior may be documented (especially in
  `COMMANDS.md` and `TROUBLESHOOTING` sections of `WIRING.md`).
- **Try the latest `main`.** The bug may already be fixed.

### What to include

A good bug report contains:

1. **Firmware commit** — the SHA of the commit you built from, or the
   version from `CHANGELOG.md`.
2. **Hardware** — board model, module model, any modifications.
3. **What you did** — the exact commands or sequence.
4. **What you expected** — the documented behavior.
5. **What happened** — the actual output, error messages, or observed
   behavior.
6. **`status` output** — the full line from the `status` command.
7. **`diag` output** — the full line from the `diag` command.
8. **Serial log** — if available, a log from boot through the failure.

### Bug report template

```markdown
## Environment
- Board: ESP32-C3 Super Mini (or other)
- Module: CC2500 PA/LNA (blue PCB, etc.)
- Firmware commit: abc1234
- Antenna: 2.4 GHz SMA dipole

## Steps to reproduce
1. Boot the firmware
2. Send `arm`
3. Wait for `ARMED`
4. Send `t 25`
5. Observe ...

## Expected
...

## Actual
...

## Output
```
ID=A1B2C3D4 idx=7
CC2500 PARTNUM=80 VERSION=04
arming: throttle neutral
ARMED
t=25
...
```

## `status` output
`state=ARMED mode=serial freq=0 power=50 limit=30 thr=25 st=0 frames=500 errors=0`

## `diag` output
`during=13 after=01 txbytes=0 TE=1 RE=0 freq=0`
```

### Security issues

For safety-critical bugs (e.g. a bug that causes the transmitter to arm
without neutral throttle), **do not open a public issue**. Contact the
maintainers directly via the email in `CODE_OF_CONDUCT.md` or via a GitHub
Security Advisory. The bug will be fixed in a private branch and disclosed
after the fix is released.

---

## Requesting features

Feature requests are welcome, but features are added only when:

1. **There is a clear use case** — "I want to do X" is fine; "it would be
   nice if" is not enough.
2. **The use case is common enough** — a feature that helps one person is
   less likely to be added than a feature that helps many.
3. **The implementation is small enough** — this is a small firmware. A
   feature that doubles the code size is not going to be accepted.
4. **The design is compatible** — the feature must not break wire format,
   must not block the RF loop, and must not weaken safety.

### Feature request template

```markdown
## What problem does this solve?
...

## What is the proposed solution?
...

## What alternatives did you consider?
...

## How would you use it?
...

## Would you be willing to implement it?
...
```

### Features currently planned

The following features are noted in the docs as planned but not implemented.
They have been discussed and are likely to be accepted if implemented:

- **NVS persistence** for `Axis` config (calibration, deadband, expo).
- **Runtime sub-trim** (`subtrim <axis> <mv>` command).
- **Dual-rate** (`rate <axis> <percent>` command).
- **Auto-calibrate** (`cal st` command that records min/mid/max over 5 s).
- **Per-axis `limit` in pot mode.**
- **Deadband smoothing** (linear ramp instead of hard snap).
- **Telemetry readback** (`telem on` command, read RSSI from CC2500).
- **Bind mode** (if the protocol has one).

If you want to implement one of these, open an issue first to avoid
duplicating work.

### Features not planned

These have been discussed and will not be implemented:

- **Wi-Fi or Bluetooth control** — out of scope, adds complexity, and the
  ESP32-C3 cannot reliably run Wi-Fi and the RF loop simultaneously.
- **Logging to SD card** — the ESP32-C3 has no SDMMC peripheral; SPI SD
  cards are possible but the RF loop timing makes it risky.
- **Onboard display** — no display in the BOM; users can use the serial
  monitor.
- **Persistent throttle state** — throttle must always be neutral after
  boot; this is a safety requirement.
- **Auto-arm without neutral check** — cannot be disabled; safety
  requirement.

---

## Code of conduct

This project follows the [Contributor Covenant](CODE_OF_CONDUCT.md). Be
kind, be respectful, assume good faith. Harassment is not tolerated.

Report issues to the maintainers. All reports are treated confidentially.

---

## License

By contributing to this project, you agree that your contributions will be
licensed under the [GNU General Public License v3.0 or later](LICENSE).

This is required by the GPLv3 license inherited from the upstream
[DIY-Multiprotocol-TX-Module](https://github.com/pascallanger/DIY-Multiprotocol-TX-Module)
project. You cannot contribute code under a different license, and you
cannot add restrictions that prevent recipients from exercising their GPLv3
rights.

If your employer requires a CLA or similar before you can contribute,
contact the maintainers before submitting. The project does not currently
require a CLA — contributions are accepted under the project license
directly.

---

## Getting help

- **Documentation** — start with [README.md](README.md), then the
  [docs/](docs/) directory.
- **Issues** — search [existing issues](../../issues) before opening a new
  one.
- **Discussions** — if the repository has GitHub Discussions enabled, use
  it for questions that are not bugs or feature requests.
- **Serial monitor** — `help` lists commands, `status` shows state,
  `diag` shows RF health.

If you are stuck, open an issue. Describe what you tried, what you
expected, and what happened. Include the `status` and `diag` output. The
maintainers will help.

---

## References

- [README.md](README.md) — project overview and quick start
- [docs/PROTOCOL.md](docs/PROTOCOL.md) — wire format, hop table, PRNG
- [docs/WIRING.md](docs/WIRING.md) — pin map, hardware notes
- [docs/CALIBRATION.md](docs/CALIBRATION.md) — pot calibration
- [docs/COMMANDS.md](docs/COMMANDS.md) — serial command reference
- [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md) — community standards
- [CHANGELOG.md](CHANGELOG.md) — version history
- [LICENSE](LICENSE) — GPLv3 text
- [Conventional Commits](https://www.conventionalcommits.org/) — commit
  message format
- [Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html) —
  base style (with deviations listed above)
- [Semantic Versioning](https://semver.org/) — version numbering
- [Keep a Changelog](https://keepachangelog.com/) — changelog format