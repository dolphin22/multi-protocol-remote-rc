// SPDX-License-Identifier: GPL-3.0-or-later
// SSD1306 OLED + PCF8574 (encoder, buttons, aux switches). Both optional.
#pragma once

#include <cstdint>

#include "model.h"
#include "telemetry.h"

struct UiStatus {
  const char      *arm;
  float            tx_volts;
  const Telemetry *telem;  // nullptr when stale
};

enum class UiEvent { kNone, kModelChanged };

class Ui {
 public:
  void begin();
  // Call often: the encoder is polled.
  UiEvent poll(Models &models);
  // Call once per RF frame: draws and sends one 128-byte page.
  void render(Models &models, const UiStatus &s);

  bool holdThrottle() const { return screen_ != kHome; }
  bool hasKeys() const { return has_keys_; }
  bool aux1() const { return pins_low_ & (1 << 5); }
  bool aux2() const { return pins_low_ & (1 << 6); }

 private:
  enum Screen { kHome, kMenu, kBind };
  static constexpr int kItems = Models::kCount + 2;  // slots, bind, trim reset

  Screen   screen_    = kHome;
  int      item_      = 0;
  bool     trim_th_   = false;
  bool     has_oled_  = false;
  bool     has_keys_  = false;
  uint8_t  pins_low_  = 0;  // bit set = contact closed
  uint8_t  stable_    = 0;
  uint8_t  raw_       = 0;
  uint32_t raw_ms_    = 0;
  uint32_t poll_ms_   = 0;
  uint32_t trim_ms_   = 0;  // nonzero: trim awaiting save
  uint8_t  enc_       = 0;
  int      enc_acc_   = 0;
  uint8_t  page_      = 0;

  void drawPage(const char *text);
};
