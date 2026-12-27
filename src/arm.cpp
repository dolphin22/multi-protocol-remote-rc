// SPDX-License-Identifier: GPL-3.0-or-later

#include "arm.h"

#include <Arduino.h>

#include "config.h"
#include "protocol.h"

void ArmState::start() {
  state_     = kArming;
  arm_start_ = millis();
  Serial.println("arming: throttle neutral");
}

void ArmState::disarm() {
  state_ = kDisarmed;
  Serial.println("disarmed");
}

const char *ArmState::name() const {
  switch (state_) {
    case kDisarmed: return "DISARMED";
    case kArming:   return "ARMING";
    case kArmed:    return "ARMED";
  }
  return "?";
}

void ArmState::update(uint16_t throttle_ch, bool pot_mode) {
  if (state_ != kArming) return;
  constexpr uint16_t kNeutralBand = 40;
  bool neutral = (abs((int)throttle_ch - (int)Protocol::kChMid) <= kNeutralBand);
  if (pot_mode && !neutral) {
    arm_start_ = millis();  // stick moved, restart timer
    return;
  }
  if (millis() - arm_start_ >= cfg::kArmMs) {
    state_ = kArmed;
    Serial.println("ARMED");
  }
}