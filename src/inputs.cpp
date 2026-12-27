// SPDX-License-Identifier: GPL-3.0-or-later

#include "inputs.h"

#include <Arduino.h>

#include "protocol.h"

uint16_t Inputs::readAxis(const Axis &a) {
  long mv = 0;
  for (int i = 0; i < 4; i++) mv += analogReadMilliVolts(a.pin);
  mv /= 4;

  // Deadband: clamp to midpoint if within +/- deadband of mid.
  if (a.deadband > 0 && abs(mv - a.mid_mv) <= a.deadband) {
    mv = a.mid_mv;
  }

  mv = constrain(mv, (long)a.min_mv, (long)a.max_mv);

  long span_lo = a.mid_mv - a.min_mv;
  long span_hi = a.max_mv - a.mid_mv;

  uint16_t v;
  if (mv < a.mid_mv) {
    v = map(mv, a.min_mv, a.mid_mv, Protocol::kChMin, Protocol::kChMid);
  } else {
    v = map(mv, a.mid_mv, a.max_mv, Protocol::kChMid, Protocol::kChMax);
  }

  // Expo: blend linear and cubic curve around midpoint.
  if (a.expo > 0.0f) {
    float norm = (mv >= a.mid_mv)
                     ? float(mv - a.mid_mv) / float(span_hi)
                     : -float(a.mid_mv - mv) / float(span_lo);
    float shaped = (1.0f - a.expo) * norm + a.expo * norm * norm * norm;
    v = (shaped >= 0.0f)
            ? Protocol::kChMid + uint16_t(shaped * (Protocol::kChMax - Protocol::kChMid))
            : Protocol::kChMid - uint16_t(-shaped * (Protocol::kChMid - Protocol::kChMin));
  }

  return a.reverse ? (Protocol::kChMin + Protocol::kChMax - v) : v;
}