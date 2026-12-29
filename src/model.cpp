// SPDX-License-Identifier: GPL-3.0-or-later
#include "model.h"

#include <Arduino.h>
#include <Preferences.h>

#include <cstring>

namespace {
constexpr uint8_t kVersion = 1;
}

void Models::load() {
  Preferences p;
  Store s{};
  if (!p.begin("tx", true)) return;
  bool ok = p.getBytes("models", &s, sizeof(s)) == sizeof(s);
  p.end();
  if (!ok || s.version != kVersion || s.active >= kCount) return;
  std::memcpy(m_, s.m, sizeof(m_));
  active_ = s.active;
  // Older firmware allowed +/-30.
  for (auto &x : m_) {
    x.trim_st = int8_t(constrain(int(x.trim_st), -kMaxTrim, kMaxTrim));
    x.trim_th = int8_t(constrain(int(x.trim_th), -kMaxTrim, kMaxTrim));
  }
}

void Models::save() {
  if (!dirty_) return;
  Store s{};
  s.version = kVersion;
  s.active  = uint8_t(active_);
  std::memcpy(s.m, m_, sizeof(m_));
  Preferences p;
  if (!p.begin("tx", false)) return;
  if (p.putBytes("models", &s, sizeof(s)) == sizeof(s)) dirty_ = false;
  p.end();
}

void Models::select(int i) {
  if (i < 0 || i >= kCount || i == active_) return;
  active_ = i;
  dirty_  = true;
}
