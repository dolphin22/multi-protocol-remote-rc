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
#include "protocol.h"
#include "radio.h"

namespace {

Protocol proto;
Radio    radio;
Inputs   inputs;
ArmState arm;
Runtime  rt;

uint32_t last_cal_print = 0;

void updateChannels() {
  uint16_t st = Protocol::kChMid;
  uint16_t th = Protocol::kChMid;
  uint16_t aux = Protocol::kChMid;

  if (rt.use_pots) {
    st  = Inputs::readAxis(inputs.st);
    th  = Inputs::readAxis(inputs.th);
    aux = Inputs::readAxis(inputs.aux);
  } else {
    if (rt.cmd_thr && millis() - rt.thr_time > cfg::kThrHoldMs) {
      rt.cmd_thr = 0;
      Serial.println("t=0 (timeout)");
    }
    st = percentToCh(rt.cmd_st);
    th = percentToCh(rt.cmd_thr);
  }

  arm.update(th, rt.use_pots);

  proto.channels[0] = st;
  // limit applies to both input modes
  uint16_t out = constrain(th, percentToCh(-rt.thr_limit), percentToCh(rt.thr_limit));
  proto.channels[1] = arm.armed() ? out : Protocol::kChMid;
  proto.channels[2] = aux;
}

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
  inputs.aux = {pins::kAux, cfg::kPotMinMv, cfg::kPotMidMv, cfg::kPotMaxMv, false, 0, 0.0f};

  rt.proto  = &proto;
  rt.radio  = &radio;
  rt.inputs = &inputs;
  rt.arm    = &arm;
  rt.thr_limit = cfg::kThrLimitDefault;
  rt.use_pots  = cfg::kPotModeDefault;

  uint32_t seed = (uint32_t)(ESP.getEfuseMac() >> 16);
  proto.init(seed);
  Serial.printf("ID=%02X%02X%02X%02X idx=%u\n",
                proto.txId()[0], proto.txId()[1], proto.txId()[2],
                proto.txId()[3], proto.chReplaced());

  while (!radio.init()) {
    Serial.println("CC2500 not found");
    delay(1000);
  }
  radio.setRadiolink(cfg::kRadiolinkDefault);
  radio.setPower(cfg::kRfPowerDefault);
  radio.setFreq(cfg::kFreqTuneDefault);

  digitalWrite(pins::kTe, HIGH);  // TX only: PA on, LNA off
  arm.start();                    // auto-arm at boot
}

void loop() {
  static uint32_t next = micros();

  if ((int32_t)(micros() - next) < 0) return;

  // Resync on overrun (e.g. after diag()'s blocking delay).
  if ((int32_t)(micros() - next) > (int32_t)Protocol::kPeriodUs) {
    next = micros() + Protocol::kPeriodUs;
  } else {
    next += Protocol::kPeriodUs;
  }

  readSerial(rt);
  sweepStep(rt);
  updateChannels();

  // Previous frame must have drained by now.
  if (rt.frames_sent && radio.txBytes() != 0) rt.tx_errors++;

  uint8_t p[Protocol::kPacketSize];
  proto.buildPacket(p);
  radio.send(p, sizeof(p), proto.nextChannel());
  rt.frames_sent++;
  radio.healthy();

  digitalWrite(pins::kLed, arm.armed() ? LOW : (millis() / 250) & 1);

  if (rt.use_pots && millis() - last_cal_print > cfg::kCalPrintMs) {
    last_cal_print = millis();
    Serial.printf("mV st=%u th=%u aux=%u\n",
                  (unsigned)analogReadMilliVolts(pins::kSt),
                  (unsigned)analogReadMilliVolts(pins::kTh),
                  (unsigned)analogReadMilliVolts(pins::kAux));
  }
}