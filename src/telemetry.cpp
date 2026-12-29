// SPDX-License-Identifier: GPL-3.0-or-later
#include "telemetry.h"

#include <cstring>

bool parseTelemetry(const uint8_t *d, size_t len, const uint8_t id[4],
                    bool radiolink, Telemetry &out) {
  // 15 byte payload + length byte + RSSI + LQI/CRC
  if (len != 18 || d[0] != 15 || !(d[17] & 0x80)) return false;
  if (std::memcmp(&d[2], id, 4) != 0) return false;

  if (radiolink) {
    if (d[6] != 0x03) return false;  // echoes our request header
    out.rssi  = d[7] & 0x7F;
    out.rx_dv = d[9];  // external battery
  } else {
    uint8_t sum = 0;
    for (int i = 1; i <= 14; i++) sum = uint8_t(sum + d[i]);
    if (d[1] != 0x00 || d[15] != sum) return false;
    uint16_t direct = uint16_t(d[11] | (d[12] << 8));
    int r = d[7] < 15 ? 15 : (d[7] > 90 ? 90 : d[7]);
    out.rssi = direct ? uint8_t(direct > 100 ? 100 : direct)
                      : uint8_t((90 - r) * 100 / 75);
    uint16_t v = uint16_t(d[9] | (d[10] << 8));
    out.rx_dv  = v > 255 ? 255 : v;
  }
  out.valid = true;
  return true;
}
