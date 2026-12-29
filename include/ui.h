// SPDX-License-Identifier: GPL-3.0-or-later
// SSD1306 OLED status screen. Optional.
#pragma once

#include <cstdint>

#include "model.h"
#include "telemetry.h"

struct UiStatus {
  const char      *arm;
  float            tx_volts;
  const Telemetry *telem;  // nullptr when stale
};

class Ui {
 public:
  void begin();
  // Call once per RF frame: draws and sends one 128-byte page.
  void render(Models &models, const UiStatus &s);

  bool    has_oled_ = false;
  uint8_t page_     = 0;

  void drawPage(const char *text);
};
