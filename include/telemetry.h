// SPDX-License-Identifier: GPL-3.0-or-later
// Receiver telemetry, ported from MPM RadioLink_cc2500.ino.
#pragma once

#include <cstddef>
#include <cstdint>

struct Telemetry {
  uint8_t  rssi     = 0;
  uint16_t rx_dv    = 0;  // decivolts (assumed unit, verify with a meter)
  bool     valid    = false;
  uint32_t stamp_ms = 0;
};

// buf is the raw RX FIFO: length byte, payload, 2 CC2500 status bytes.
bool parseTelemetry(const uint8_t *buf, size_t len, const uint8_t id[4],
                    bool radiolink, Telemetry &out);
