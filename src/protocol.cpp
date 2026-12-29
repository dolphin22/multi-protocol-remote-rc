// SPDX-License-Identifier: GPL-3.0-or-later

#include "protocol.h"

#include <cstring>

// ---- PRNG and hop table ----
uint32_t Protocol::prng(uint32_t r) {
  return 0xA5E2A705UL * r + 0x754DB79BUL;
}

void Protocol::shuffle(uint32_t seed) {
  uint32_t id = seed * 0xF65EF9F9UL + 0x2EDDF6CAUL;
  rnd2_ = id;
  for (int i = 0; i < 31; i++) id = prng(id);
  rnd1_ = id;
  for (int i = 0; i < 16; i++) {
    uint8_t r = ((rnd2_ >> 16) + rnd2_ + (rnd1_ >> 16) + rnd1_) & 0x0F;
    rnd2_ = prng(rnd2_);
    rnd1_ = prng(rnd1_);
    uint8_t t = hop_tab_[r];
    hop_tab_[r] = hop_tab_[i];
    hop_tab_[i] = t;
  }
}

void Protocol::buildHopTable() {
  uint8_t inc = 3 * (tx_id_[0] & 3);
  for (int i = 0; i < 16; i++) hop_tab_[i] = 12 * i + inc;
  shuffle(tx_id_[0] + (tx_id_[1] << 8));
  shuffle(tx_id_[2] + (tx_id_[3] << 8));
  if (inc == 9) inc = 6;
  // ch_replaced_ == 16 means "no replacement" per protocol; overwriting
  // slot 16 is intentional and matches MPM behavior.
  hop_tab_[ch_replaced_] = 12 * 16 + inc;
}

void Protocol::init(uint32_t seed) {
  std::memcpy(tx_id_, &seed, 4);
  ch_replaced_ = (tx_id_[0] ^ tx_id_[1] ^ tx_id_[2] ^ tx_id_[3]) % 17;
  buildHopTable();
  // Seed the per-frame pseudo value from the ID so two TXs on the same
  // channel don't produce identical sync headers.
  pseudo_ = tx_id_[0] | (uint32_t(tx_id_[1]) << 8);
}

// ---- Packet assembly ----
void Protocol::encodeChannels(uint8_t *p, size_t *idx) {
  uint32_t bits = 0;
  int n = 0;
  for (int i = 0; i < 16; i++) {
    uint32_t v = (i < 8) ? channels[i] : failsafe[i - 8];
    bits |= v << n;
    n += 11;
    while (n >= 8) {
      p[(*idx)++] = bits & 0xFF;
      bits >>= 8;
      n -= 8;
    }
  }
}

void Protocol::updatePseudo() {
  pseudo_ = ((pseudo_ * 0xAA) + 0x03) % 0x7673;
}

void Protocol::appendChecksum(uint8_t *p) {
  uint8_t sum = 0;
  for (int i = 1; i <= 32; i++) sum += p[i];
  p[33] = sum;
}

void Protocol::buildPacket(uint8_t *p, bool telemetry) {
  p[0] = 33;      // length
  p[1] = telemetry ? 0x03 : 0x01;  // 0x02 = telemetry request
  std::memcpy(&p[2], tx_id_, 4);

  size_t idx = 6;
  encodeChannels(p, &idx);

  updatePseudo();
  p[28] = pseudo_ & 0xFF;
  p[29] = pseudo_ >> 8;
  p[30] = 0;
  p[31] = 0;
  p[32] = ch_replaced_;
  appendChecksum(p);
}

uint8_t Protocol::nextChannel() {
  return hop_tab_[pseudo_ & 0x0F];
}