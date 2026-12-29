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
constexpr int kSt   = 0;
constexpr int kTh   = 1;
constexpr int kVbat = 3;   // TX battery through a divider
constexpr int kSda  = 9;   // strap pin; the I2C pull-up keeps it high
constexpr int kScl  = 8;   // strap pin, shared with the onboard LED
constexpr int kAux1 = 2;   // CH3 switch to GND; strap pin, leave open at reset
constexpr int kAux2 = 21;  // CH4 switch to GND via 1k; UART0 TX at reset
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
constexpr float    kVbatRatio = 127.0f / 27.0f; // 100k over 27k
constexpr uint32_t kRxWindowUs = 10500;       // TX done, start listening
constexpr uint32_t kTelemStaleMs = 2000;
// Pot endpoints in mV for a pot across 3V3. C3 ADC is specified to ~2500 mV.
// Calibrate these to your wheel and trigger.
constexpr int      kPotMinMv        = 100;
constexpr int      kPotMidMv        = 1650;
constexpr int      kPotMaxMv        = 2500;
// Throttle readings outside this window mean a short or broken wire.
constexpr uint32_t kPotFaultLoMv    = 30;
constexpr uint32_t kPotFaultHiMv    = 3100;
constexpr int      kPotFaultFrames  = 5;
constexpr int      kSweepStep       = 10;
constexpr int      kSweepMax        = 100;
constexpr uint32_t kSweepDwellMs    = 3000;
constexpr size_t   kSerialBuf       = 64;
constexpr int      kSerialDrain     = 64;
constexpr uint32_t kHealthCheckMs   = 5000;
}  // namespace cfg