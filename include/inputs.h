// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

struct Axis {
  int   pin       = 0;
  int   min_mv    = 100;
  int   mid_mv    = 1500;
  int   max_mv    = 2900;
  bool  reverse   = false;
  int   deadband  = 0;     // mV around mid treated as neutral
  float expo      = 0.0f;  // 0..1, applied after linear map
};

class Inputs {
 public:
  Axis st  {0, 100, 1500, 2900, false, 0, 0.0f};
  Axis th  {1, 100, 1500, 2900, false, 0, 0.0f};
  Axis aux {3, 100, 1500, 2900, false, 0, 0.0f};

  // Read a single axis into channel units (kChMin..kChMax).
  static uint16_t readAxis(const Axis &a);
};