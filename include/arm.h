// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

class ArmState {
 public:
  enum State { kDisarmed, kArming, kArmed };

  void start();
  void disarm();
  void update(uint16_t throttle_ch, bool pot_mode);

  bool  armed() const { return state_ == kArmed; }
  State state() const { return state_; }
  const char *name() const;

 private:
  State    state_    = kDisarmed;
  uint32_t arm_start_ = 0;
};