// SPDX-License-Identifier: GPL-3.0-or-later
#include "model.h"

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
