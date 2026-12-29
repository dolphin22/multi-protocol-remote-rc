// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2024 <your name>
//
// Compile-time configuration. Edit here, not in the sources.

#pragma once

#include <Arduino.h>

// ---- Pin map (ESP32-C3 Super Mini) ----
namespace pins {
constexpr int kSck  = 4;
constexpr int kMiso = 5;
constexpr int kMosi = 6;
constexpr int kCs   = 7;
constexpr int kTe   = 10;  // PA enable (TX)
constexpr int kRe   = 20;  // LNA enable (RX)
constexpr int kLed  = 8;   // active low
constexpr int kSt   = 0;
constexpr int kTh   = 1;
constexpr int kVbat = 3;   // TX battery through a divider
constexpr int kSda  = 9;   // strap pin; the I2C pull-up keeps it high
constexpr int kScl  = 21;
}  // namespace pins

// ---- User defaults ----
namespace cfg {
constexpr uint8_t  kRfPowerDefault = 0x50;  // PATABLE, ~-30 dBm before PA
constexpr int      kFreqTuneDefault = 0;    // FSCTRL0 signed offset
constexpr uint32_t kArmMs           = 3000;
constexpr uint32_t kThrHoldMs       = 2000;
constexpr uint32_t kCalPrintMs      = 500;
constexpr int      kThrLimitDefault = 30;   // percent, serial and pot
constexpr bool     kPotModeDefault  = true; // boot on pots, no USB needed
constexpr uint8_t  kOledAddr = 0x3C;
constexpr uint8_t  kKeysAddr = 0x20;          // PCF8574
constexpr float    kVbatRatio = 127.0f / 27.0f; // 100k over 27k
constexpr uint32_t kRxWindowUs = 10500;       // TX done, start listening
constexpr uint32_t kTelemStaleMs = 2000;
// Pot endpoints in mV for a pot across 3V3. C3 ADC is specified to ~2500 mV.
// Calibrate these to your wheel and trigger.
constexpr int      kPotMinMv        = 100;
constexpr int      kPotMidMv        = 1650;
constexpr int      kPotMaxMv        = 2500;
constexpr int      kSweepStep       = 10;
constexpr int      kSweepMax        = 100;
constexpr uint32_t kSweepDwellMs    = 3000;
constexpr size_t   kSerialBuf       = 64;
constexpr int      kSerialDrain     = 64;
constexpr uint32_t kHealthCheckMs   = 5000;
}  // namespace cfg