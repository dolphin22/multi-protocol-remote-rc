// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui.h"

#include <Arduino.h>
#include <Wire.h>

#include <cstdio>

#include "config.h"
#include "font5x7.h"

namespace {
constexpr uint8_t kEncA = 1 << 0, kEncB = 1 << 1, kEncSw = 1 << 2,
                  kBtnBind = 1 << 3, kBtnBack = 1 << 4;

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
  has_keys_ = present(cfg::kKeysAddr);
  has_oled_ = present(cfg::kOledAddr);
  if (has_keys_) {
    Wire.beginTransmission(cfg::kKeysAddr);
    Wire.write(uint8_t(0xFF));  // all inputs
    Wire.endTransmission();
  }
  Wire.setClock(400000);
  if (has_oled_) {
    const uint8_t init[] = {0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
                            0x8D, 0x14, 0x20, 0x02, 0xA1, 0xC8, 0xDA, 0x12,
                            0x81, 0x7F, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0xAF};
    for (uint8_t c : init) command(c);
  }
  Serial.printf("oled=%d keys=%d\n", has_oled_, has_keys_);
}

UiEvent Ui::poll(Models &models) {
  uint32_t now = millis();
  if (!has_keys_ || now - poll_ms_ < 2) return UiEvent::kNone;
  poll_ms_ = now;
  Wire.setClock(100000);  // PCF8574 limit
  const bool got = Wire.requestFrom(int(cfg::kKeysAddr), 1) == 1;
  const int  value = got ? Wire.read() : 0xFF;
  Wire.setClock(400000);
  if (!got) {
    pins_low_ = 0;
    return UiEvent::kNone;
  }
  pins_low_ = uint8_t(~value);

  // Quadrature: 4 valid transitions per detent.
  static const int8_t kStep[16] = {0, -1, 1, 0, 1, 0, 0, -1,
                                   -1, 0, 0, 1, 0, 1, -1, 0};
  uint8_t ab = pins_low_ & (kEncA | kEncB);
  enc_acc_ += kStep[(enc_ << 2) | ab];
  enc_ = ab;
  int turn = 0;
  if (enc_acc_ >= 4) turn = 1, enc_acc_ = 0;
  if (enc_acc_ <= -4) turn = -1, enc_acc_ = 0;

  // Debounced button presses.
  uint8_t b = pins_low_ & (kEncSw | kBtnBind | kBtnBack);
  if (b != raw_) raw_ = b, raw_ms_ = now;
  uint8_t pressed = 0;
  if (now - raw_ms_ >= 20 && raw_ != stable_) {
    pressed = uint8_t(raw_ & ~stable_);
    stable_ = raw_;
  }

  Model &m = models.current();
  switch (screen_) {
    case kHome:
      if (turn) {
        int8_t &t = trim_th_ ? m.trim_th : m.trim_st;
        t = int8_t(constrain(t + turn, -Models::kMaxTrim, Models::kMaxTrim));
        models.touch();
        trim_ms_ = now | 1;
      }
      if (trim_ms_ && now - trim_ms_ > 3000) trim_ms_ = 0, models.save();
      if (pressed & kEncSw) trim_th_ = !trim_th_;
      if (pressed & kBtnBack) screen_ = kMenu, item_ = models.active();
      if (pressed & kBtnBind) screen_ = kBind;
      break;
    case kMenu:
      if (turn) item_ = (item_ + turn + kItems) % kItems;
      if (pressed & kBtnBack) {
        screen_ = kHome;
        models.save();
      }
      if (pressed & (kEncSw | kBtnBind)) {
        if (item_ < Models::kCount) {
          models.select(item_);
          models.save();
          screen_ = kHome;
          return UiEvent::kModelChanged;
        }
        if (item_ == Models::kCount) {
          screen_ = kBind;
        } else {
          m.trim_st = m.trim_th = 0;
          models.touch();
          models.save();
          screen_ = kHome;
        }
      }
      break;
    case kBind:
      if (pressed & kBtnBack) screen_ = kHome;
      break;
  }
  return UiEvent::kNone;
}

void Ui::render(Models &models, const UiStatus &s) {
  if (!has_oled_) return;
  char line[22] = "";
  const Model &m    = models.current();
  const char *proto = m.radiolink ? "RADIOLINK" : "DUMBO";

  if (screen_ == kHome) {
    switch (page_) {
      case 0: snprintf(line, sizeof(line), "M%d %s", models.active() + 1, proto); break;
      case 1: snprintf(line, sizeof(line), "%s", s.arm); break;
      case 2: snprintf(line, sizeof(line), "TX %.1fV", double(s.tx_volts)); break;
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
        bool th = page_ == 7;
        int  t  = th ? m.trim_th : m.trim_st;
        char bar[14] = "------+------";
        bar[6 + t * 6 / Models::kMaxTrim] = '*';
        snprintf(line, sizeof(line), "%c%s %s %+d", th == trim_th_ ? '>' : ' ',
                 th ? "TH" : "ST", bar, t);
        break;
      }
    }
  } else if (screen_ == kMenu) {
    char mark = page_ == item_ ? '>' : ' ';
    if (page_ < Models::kCount) {
      snprintf(line, sizeof(line), "%cMODEL %d%s", mark, page_ + 1,
               page_ == models.active() ? " *" : "");
    } else if (page_ == Models::kCount) {
      snprintf(line, sizeof(line), "%cBIND", mark);
    } else if (page_ == Models::kCount + 1) {
      snprintf(line, sizeof(line), "%cTRIM RESET", mark);
    }
  } else {
    const char *text[8] = {"BIND", proto, "", "PRESS THE BUTTON ON",
                           "THE RECEIVER NOW", "", "THROTTLE IS HELD", "BACK = DONE"};
    snprintf(line, sizeof(line), "%s", text[page_]);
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
