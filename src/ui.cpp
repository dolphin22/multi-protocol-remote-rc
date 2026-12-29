// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui.h"

#include <Arduino.h>
#include <Wire.h>

#include <cstdio>

#include "config.h"
#include "font5x7.h"

namespace {
bool present(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

void command(uint8_t c) {
  Wire.beginTransmission(cfg::kOledAddr);
  Wire.write(uint8_t(0x00));
  Wire.write(c);
  Wire.endTransmission();
}
}  // namespace

void Ui::begin() {
  Wire.begin(pins::kSda, pins::kScl, 100000);
  Wire.setTimeOut(5);  // a stuck bus must not stall RF for long
  has_oled_ = present(cfg::kOledAddr);
  Wire.setClock(400000);
  if (has_oled_) {
    const uint8_t init[] = {0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
                            0x8D, 0x14, 0x20, 0x02, 0xA1, 0xC8, 0xDA, 0x12,
                            0x81, 0x7F, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0xAF};
    for (uint8_t c : init) command(c);
  }
  Serial.printf("oled=%d\n", has_oled_);
}

void Ui::render(Models &models, const UiStatus &s) {
  if (!has_oled_) return;
  char line[22] = "";
  const Model &m    = models.current();
  const char *proto = m.radiolink ? "RADIOLINK" : "DUMBO";

  switch (page_) {
    case 0: snprintf(line, sizeof(line), "M%d %s", models.active() + 1, proto); break;
    case 1: snprintf(line, sizeof(line), "%s", s.arm); break;
    case 2:
      snprintf(line, sizeof(line), "TX %.1fV", double(s.tx_volts));
      break;
    case 3:
      if (s.telem) snprintf(line, sizeof(line), "RX %u.%uV", s.telem->rx_dv / 10, s.telem->rx_dv % 10);
      else snprintf(line, sizeof(line), "RX --.-V");
      break;
    case 4:
      if (s.telem) snprintf(line, sizeof(line), "RSSI %u", s.telem->rssi);
      else snprintf(line, sizeof(line), "RSSI --");
      break;
    case 6:
    case 7: {
      const bool th = page_ == 7;
      const int  t  = th ? m.trim_th : m.trim_st;
      char bar[14] = "------+------";
      bar[6 + t * 6 / Models::kMaxTrim] = '*';
      snprintf(line, sizeof(line), "%s %s %+d", th ? "TH" : "ST", bar, t);
      break;
    }
  }

  drawPage(line);
  page_ = uint8_t((page_ + 1) & 7);
}

void Ui::drawPage(const char *text) {
  command(uint8_t(0xB0 | page_));
  command(0x00);
  command(0x10);
  uint8_t px[128] = {0};
  for (int i = 0; i < 21 && text[i]; i++) {
    int c = text[i] - 32;
    if (c < 0 || c >= 59) continue;
    for (int k = 0; k < 5; k++) px[i * 6 + k] = kFont[c][k];
  }
  for (int i = 0; i < 128; i += 32) {
    Wire.beginTransmission(cfg::kOledAddr);
    Wire.write(uint8_t(0x40));
    Wire.write(&px[i], 32);
    Wire.endTransmission();
  }
}
