// SPDX-License-Identifier: GPL-3.0-or-later

#include "commands.h"

#include <Arduino.h>
#include <cstdlib>
#include <cstring>

#include "arm.h"
#include "config.h"
#include "inputs.h"
#include "model.h"
#include "protocol.h"
#include "radio.h"

// ---- helpers ----
uint16_t percentToCh(int pct) {
  long span = Protocol::kChMax - Protocol::kChMid;
  return Protocol::kChMid + (long)pct * span / 100;
}

void stopOutputs(Runtime &rt) {
  rt.cmd_thr  = 0;
  rt.cmd_st   = 0;
  rt.thr_time = millis();
}

void setFreq(Runtime &rt, int f) {
  rt.radio->setFreq(f);
}

void applyModel(Runtime &rt) {
  stopOutputs(rt);
  rt.radio->setRadiolink(rt.models->current().radiolink);
  rt.proto->init(Models::idFor(rt.board_id, rt.models->active()));
  // Re-arm with neutral throttle, but never undo a disarm.
  if (rt.arm->state() != ArmState::kDisarmed) rt.arm->start();
  rt.telem_reset = true;
}

// ---- command table ----
namespace {

struct Cmd {
  const char *name;
  void (*fn)(Runtime &, const char *arg, bool has_num, long num);
  const char *help;
};

void cmdX(Runtime &rt, const char *, bool, long) {
  stopOutputs(rt);
  Serial.println("stop");
}

void cmdDiag(Runtime &rt, const char *, bool, long) {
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

void cmdFreq(Runtime &rt, const char *, bool has_num, long num) {
  if (!has_num) { Serial.println("freq <n>"); return; }
  rt.sweeping = false;
  setFreq(rt, (int)num);
}

void cmdSweep(Runtime &rt, const char *, bool, long) {
  rt.sweeping   = true;
  rt.sweep_time = millis();
  setFreq(rt, -cfg::kSweepMax);
}

void cmdStopSweep(Runtime &rt, const char *, bool, long) {
  rt.sweeping = false;
  Serial.printf("held at freq=%d\n", rt.radio->freq());
}

void cmdPower(Runtime &rt, const char *arg, bool, long) {
  if (!arg) { Serial.println("power <50|97|6E|7F>"); return; }
  uint8_t pw = (uint8_t)strtol(arg, nullptr, 16);
  if (!rt.radio->setPower(pw)) Serial.println("power: 50 97 6E 7F");
}

void cmdProtocol(Runtime &rt, const char *arg, bool, long) {
  if (!arg || (strcmp(arg, "dumbo") != 0 && strcmp(arg, "radiolink") != 0)) {
    Serial.println("protocol <dumbo|radiolink>");
    return;
  }
  rt.models->current().radiolink = strcmp(arg, "radiolink") == 0;
  rt.models->touch();
  rt.models->save();
  applyModel(rt);
}

void cmdModel(Runtime &rt, const char *, bool has_num, long num) {
  if (!has_num || num < 1 || num > Models::kCount) { Serial.println("model <1..3>"); return; }
  rt.models->select(int(num) - 1);
  rt.models->save();
  applyModel(rt);
}

void cmdTrim(Runtime &rt, const char *arg, bool, long) {
  const char *val = strtok(nullptr, " ");
  const bool  st  = arg && strcmp(arg, "st") == 0;
  const bool  th  = arg && strcmp(arg, "th") == 0;
  char *end = nullptr;
  const long v = val ? strtol(val, &end, 10) : 0;
  if ((!st && !th) || !val || end == val || *end != '\0') {
    Serial.println("trim <st|th> <-10..10>");
    return;
  }
  Model &m = rt.models->current();
  const int8_t t = int8_t(constrain(v, -long(Models::kMaxTrim), long(Models::kMaxTrim)));
  (st ? m.trim_st : m.trim_th) = t;
  rt.models->touch();
  rt.models->save();
  Serial.printf("trim %s=%d\n", arg, t);
}

void cmdArm(Runtime &rt, const char *, bool, long) {
  stopOutputs(rt);
  rt.arm->start();
}

void cmdDisarm(Runtime &rt, const char *, bool, long) {
  stopOutputs(rt);
  rt.arm->disarm();
}

void cmdPot(Runtime &rt, const char *, bool, long) {
  stopOutputs(rt);
  rt.arm->disarm();
  rt.use_pots = true;
  Serial.println("mode=pot");
}

void cmdSerial(Runtime &rt, const char *, bool, long) {
  stopOutputs(rt);
  rt.arm->disarm();
  rt.use_pots = false;
  Serial.println("mode=serial");
}

void cmdThr(Runtime &rt, const char *, bool has_num, long num) {
  if (!has_num) { Serial.println("t <-100..100>"); return; }
  if (rt.use_pots || !rt.arm->armed()) {
    Serial.println("ignored: not armed in serial mode");
    return;
  }
  rt.cmd_thr  = constrain((int)num, -rt.thr_limit, rt.thr_limit);
  rt.thr_time = millis();
  Serial.printf("t=%d\n", rt.cmd_thr);
}

void cmdSteer(Runtime &rt, const char *, bool has_num, long num) {
  if (!has_num) { Serial.println("s <-100..100>"); return; }
  rt.cmd_st = constrain((int)num, -100, 100);
  Serial.printf("s=%d\n", rt.cmd_st);
}

void cmdLimit(Runtime &rt, const char *, bool has_num, long num) {
  if (!has_num) { Serial.println("limit <0..100>"); return; }
  rt.thr_limit = constrain((int)num, 0, 100);
  rt.cmd_thr   = constrain(rt.cmd_thr, -rt.thr_limit, rt.thr_limit);
  Serial.printf("limit=%d\n", rt.thr_limit);
}

void cmdStatus(Runtime &rt, const char *, bool, long) {
  Serial.printf(
      "state=%s proto=%s mode=%s freq=%d power=%02X limit=%d thr=%d st=%d frames=%u "
      "errors=%u\n",
      rt.arm->name(), rt.radio->radiolink() ? "radiolink" : "dumbo",
      rt.use_pots ? "pot" : "serial", rt.radio->freq(),
      rt.radio->power(), rt.thr_limit, rt.cmd_thr, rt.cmd_st,
      (unsigned)rt.frames_sent, (unsigned)rt.tx_errors);
}

void cmdStats(Runtime &rt, const char *, bool, long) {
  Serial.printf("frames=%u tx_errors=%u uptime_ms=%u\n",
                (unsigned)rt.frames_sent, (unsigned)rt.tx_errors,
                (unsigned)millis());
}

void cmdHelp(Runtime &, const char *, bool, long);

const Cmd kCmds[] = {
    {"protocol",  cmdProtocol,  "protocol <dumbo|radiolink>"},
    {"model",     cmdModel,     "model <1..3>"},
    {"trim",      cmdTrim,      "trim <st|th> <-10..10>"},
    {"arm",       cmdArm,       "start arming sequence"},
    {"disarm",    cmdDisarm,    "disarm immediately"},
    {"x",         cmdX,         "stop outputs"},
    {"t",         cmdThr,       "t <-100..100> throttle percent"},
    {"s",         cmdSteer,     "s <-100..100> steering percent"},
    {"limit",     cmdLimit,     "limit <0..100> throttle clamp"},
    {"pot",       cmdPot,       "use potentiometer inputs"},
    {"serial",    cmdSerial,    "use serial inputs"},
    {"status",    cmdStatus,    "print current state"},
    {"stats",     cmdStats,     "print frame counters"},
    {"diag",      cmdDiag,      "one-frame RF diagnostic"},
    {"freq",      cmdFreq,      "freq <n> FSCTRL0 offset"},
    {"sweep",     cmdSweep,     "sweep freq -100..100"},
    {"stopsweep", cmdStopSweep, "stop frequency sweep"},
    {"power",     cmdPower,     "power <50|97|6E|7F>"},
    {"help",      cmdHelp,      "list commands"},
};

void cmdHelp(Runtime &, const char *, bool, long) {
  for (const auto &c : kCmds) {
    Serial.printf("  %-10s %s\n", c.name, c.help);
  }
}

}  // namespace

// ---- dispatch ----
namespace {
const Cmd *findCommand(const char *name) {
  for (const auto &c : kCmds) {
    if (strcmp(c.name, name) == 0) return &c;
  }
  return nullptr;
}
}  // namespace

void handleLine(Runtime &rt, char *line) {
  char *cmd = strtok(line, " ");
  if (!cmd) return;
  char *arg = strtok(nullptr, " ");
  char *end = nullptr;
  long  v   = arg ? strtol(arg, &end, 10) : 0;
  bool  num = arg && end != arg && *end == '\0';

  const Cmd *c = findCommand(cmd);
  if (!c) {
    Serial.println("unknown command; try 'help'");
    return;
  }
  c->fn(rt, arg, num, v);
}

// ---- non-blocking line reader ----
void readSerial(Runtime &rt) {
  static char   buf[cfg::kSerialBuf];
  static size_t len      = 0;
  static bool   overflow = false;

  for (int n = 0; n < cfg::kSerialDrain && Serial.available() > 0; n++) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      buf[len] = '\0';
      if (!overflow) {
        handleLine(rt, buf);
      } else {
        Serial.println("line too long");
      }
      len      = 0;
      overflow = false;
    } else if (len < sizeof(buf) - 1) {
      buf[len++] = c;
    } else {
      overflow = true;
    }
  }
}

// ---- sweep ----
void sweepStep(Runtime &rt) {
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