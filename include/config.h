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
constexpr int kAux  = 3;
}  // namespace pins

// ---- User defaults ----
namespace cfg {
constexpr uint8_t  kRfPowerDefault = 0x50;  // PATABLE, ~-30 dBm before PA
constexpr int      kFreqTuneDefault = 0;    // FSCTRL0 signed offset
constexpr uint32_t kArmMs           = 3000;
constexpr uint32_t kThrHoldMs       = 2000;
constexpr uint32_t kCalPrintMs      = 500;
constexpr int      kThrLimitDefault = 30;   // percent
constexpr int      kSweepStep       = 10;
constexpr int      kSweepMax        = 100;
constexpr uint32_t kSweepDwellMs    = 3000;
constexpr size_t   kSerialBuf       = 64;
constexpr int      kSerialDrain     = 64;
constexpr uint32_t kHealthCheckMs   = 5000;
}  // namespace cfg