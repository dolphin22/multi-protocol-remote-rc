// SPDX-License-Identifier: GPL-3.0-or-later
//
// DumboRC (P6FG etc.) TX: ESP32-C3 Super Mini + CC2500 PA/LNA module.
// Board: "ESP32C3 Dev Module", USB CDC On Boot: Enabled.

#include <Arduino.h>
#include <SPI.h>

#include "arm.h"
#include "commands.h"
#include "config.h"
#include "inputs.h"
#include "model.h"
#include "protocol.h"
#include "radio.h"
#include "telemetry.h"
#include "ui.h"

namespace {

Protocol proto;
Radio    radio;
Inputs   inputs;
ArmState arm;
Runtime  rt;
Models    models;
Ui        ui;
Telemetry telem;
float     tx_volts    = 0;
uint8_t   slot_frame  = 0;
bool      rx_pending  = false;
uint32_t  rx_at       = 0;

uint32_t last_cal_print = 0;

void updateChannels() {
  uint16_t st = Protocol::kChMid;
  uint16_t th = Protocol::kChMid;

  if (rt.use_pots) {
    st = Inputs::readAxis(inputs.st);
    th = Inputs::readAxis(inputs.th);
  } else {
    if (rt.cmd_thr && millis() - rt.thr_time > cfg::kThrHoldMs) {
      rt.cmd_thr = 0;
      Serial.println("t=0 (timeout)");
    }
    st = percentToCh(rt.cmd_st);
    th = percentToCh(rt.cmd_thr);
  }

  arm.update(th, rt.use_pots);

  const Model &m = models.current();
  auto trimmed = [](uint16_t v, int pct) {
    int out = int(v) + int(percentToCh(pct)) - int(Protocol::kChMid);
    return uint16_t(constrain(out, int(Protocol::kChMin), int(Protocol::kChMax)));
  };
  const uint16_t neutral = trimmed(Protocol::kChMid, m.trim_th);
  const uint16_t lo      = percentToCh(-rt.thr_limit);
  const uint16_t hi      = percentToCh(rt.thr_limit);
  uint16_t out = trimmed(th, m.trim_th);
  out          = constrain(out, lo, hi);  // limit applies to both input modes

  const bool drive = arm.armed() && !ui.holdThrottle();
  proto.channels[0] = trimmed(st, m.trim_st);
  proto.channels[1] = drive ? out : neutral;
  auto sw = [](bool on) -> uint16_t {
    if (!ui.hasKeys()) return Protocol::kChMid;
    return on ? Protocol::kChMax : Protocol::kChMin;
  };
  proto.channels[2] = sw(ui.aux1());
  proto.channels[3] = sw(ui.aux2());

  proto.failsafe[0] = trimmed(Protocol::kChMid, m.trim_st);
  proto.failsafe[1] = neutral;
  proto.failsafe[2] = proto.channels[2];
  proto.failsafe[3] = proto.channels[3];
}

void readTelemetry() {
  if (!rx_pending) return;
  rx_pending = false;
  uint8_t buf[64];
  size_t  n = radio.readRx(buf, sizeof(buf));
  if (parseTelemetry(buf, n, proto.txId(), radio.radiolink(), telem)) {
    telem.stamp_ms = millis();
    slot_frame     = 0;
  }
}

bool telemFresh() { return telem.valid && millis() - telem.stamp_ms < cfg::kTelemStaleMs; }

}  // namespace

void setup() {
  pinMode(pins::kTe, OUTPUT);
  digitalWrite(pins::kTe, LOW);
  pinMode(pins::kRe, OUTPUT);
  digitalWrite(pins::kRe, LOW);
  pinMode(pins::kLed, OUTPUT);
  digitalWrite(pins::kLed, HIGH);

  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(0);  // never stall RF when no host
#endif
  delay(1500);

  SPI.begin(pins::kSck, pins::kMiso, pins::kMosi, -1);

  inputs.st  = {pins::kSt,  cfg::kPotMinMv, cfg::kPotMidMv, cfg::kPotMaxMv, false, 0, 0.0f};
  inputs.th  = {pins::kTh,  cfg::kPotMinMv, cfg::kPotMidMv, cfg::kPotMaxMv, false, 0, 0.0f};

  rt.proto  = &proto;
  rt.radio  = &radio;
  rt.inputs = &inputs;
  rt.arm    = &arm;
  rt.thr_limit = cfg::kThrLimitDefault;
  rt.use_pots  = cfg::kPotModeDefault;

  models.load();
  rt.models   = &models;
  rt.board_id = (uint32_t)(ESP.getEfuseMac() >> 16);
  proto.init(Models::idFor(rt.board_id, models.active()));
  Serial.printf("ID=%02X%02X%02X%02X idx=%u\n",
                proto.txId()[0], proto.txId()[1], proto.txId()[2],
                proto.txId()[3], proto.chReplaced());

  while (!radio.init()) {
    Serial.println("CC2500 not found");
    delay(1000);
  }
  radio.setRadiolink(models.current().radiolink);
  radio.setPower(cfg::kRfPowerDefault);
  radio.setFreq(cfg::kFreqTuneDefault);

  ui.begin();
  arm.start();                    // auto-arm at boot
}

void loop() {
  static uint32_t next = micros();

  if (ui.poll(models) == UiEvent::kModelChanged) {
    applyModel(rt);
    telem.valid = false;
    rx_pending  = false;
  }

  static bool held = false;
  if (held && !ui.holdThrottle()) arm.start();
  held = ui.holdThrottle();

  if (rx_at && (int32_t)(micros() - rx_at) >= 0) {
    rx_at = 0;
    radio.startRx();
    rx_pending = true;
  }

  if ((int32_t)(micros() - next) < 0) return;

  // Resync on overrun (e.g. after diag()'s blocking delay).
  if ((int32_t)(micros() - next) > (int32_t)Protocol::kPeriodUs) {
    next = micros() + Protocol::kPeriodUs;
  } else {
    next += Protocol::kPeriodUs;
  }

  readTelemetry();
  readSerial(rt);
  sweepStep(rt);
  updateChannels();

  // Previous frame must have drained by now.
  if (rt.frames_sent && radio.txBytes() != 0) rt.tx_errors++;

  uint8_t p[Protocol::kPacketSize];
  // As MPM: frames 4 and 5 of every 6 ask the receiver to reply.
  const bool ask = slot_frame > 3;
  slot_frame     = uint8_t((slot_frame + 1) % 6);
  proto.buildPacket(p, ask);
  radio.send(p, sizeof(p), proto.nextChannel());
  rx_at = ask ? (micros() + cfg::kRxWindowUs) | 1 : 0;
  rt.frames_sent++;
  radio.healthy();

  digitalWrite(pins::kLed, arm.armed() ? LOW : (millis() / 250) & 1);

  tx_volts += 0.05f * (analogReadMilliVolts(pins::kVbat) * cfg::kVbatRatio / 1000.0f - tx_volts);
  ui.render(models, {arm.name(), tx_volts, telemFresh() ? &telem : nullptr});

  if (rt.use_pots && millis() - last_cal_print > cfg::kCalPrintMs) {
    last_cal_print = millis();
    Serial.printf("mV st=%u th=%u\n",
                  (unsigned)analogReadMilliVolts(pins::kSt),
                  (unsigned)analogReadMilliVolts(pins::kTh));
  }
}