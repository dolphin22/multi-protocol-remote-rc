// SPDX-License-Identifier: GPL-3.0-or-later
// Three model slots, persisted in NVS. Protocol and ID are never shared.
#pragma once

#include <cstdint>

struct Model {
  uint8_t radiolink;
  int8_t  trim_st;  // percent
  int8_t  trim_th;
};

class Models {
 public:
  static constexpr int kCount   = 3;
  static constexpr int kMaxTrim = 30;

  void load();
  void save();  // writes only if something changed
  Model &current() { return m_[active_]; }
  int    active() const { return active_; }
  void   select(int i);
  void   touch() { dirty_ = true; }
  // Slot 0 keeps the board ID, so receivers bound earlier still work.
  static uint32_t idFor(uint32_t board, int slot) {
    return board ^ (0x9E3779B9UL * uint32_t(slot));
  }

 private:
  struct Store {
    uint8_t version;
    uint8_t active;
    Model   m[kCount];
  };
  Model m_[kCount] = {{0, 0, 0}, {1, 0, 0}, {0, 0, 0}};
  int   active_    = 0;
  bool  dirty_     = false;
};
