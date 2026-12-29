// SPDX-License-Identifier: GPL-3.0-or-later
//
// RadioLink / DumboRC over-air protocol.
// Ported from DIY-Multiprotocol-TX-Module RadioLink_cc2500.ino (GPLv3).

#pragma once

#include <cstdint>
#include <cstddef>

class Protocol {
 public:
  static constexpr uint16_t kChMin = 170;
  static constexpr uint16_t kChMid = 1023;
  static constexpr uint16_t kChMax = 1876;
  static constexpr uint32_t kPeriodUs = 19900;
  static constexpr size_t   kPacketSize = 34;

  // Initialise from a 32-bit board-unique seed (e.g. efuse MAC low bits).
  void init(uint32_t seed);

  // Encode current channels + failsafe into a 34-byte packet.
  void buildPacket(uint8_t out[kPacketSize], bool telemetry = false);

  // Sent as channels 9..16: what the receiver does on signal loss.
  uint16_t failsafe[8] = {kChMid, kChMid, kChMid, kChMid,
                          kChMid, kChMid, kChMid, kChMid};

  // Channel (0..255) to tune to for the next frame. Advances PRNG.
  uint8_t nextChannel();

  // Mutable channel array (indices 0..2 used by firmware, 3..7 for future).
  uint16_t channels[8] = {kChMid, kChMid, kChMid, kChMid,
                          kChMid, kChMid, kChMid, kChMid};

  const uint8_t *txId() const { return tx_id_; }
  uint8_t        chReplaced() const { return ch_replaced_; }

 private:
  static uint32_t prng(uint32_t r);

  uint8_t  tx_id_[4]    = {0};
  uint8_t  hop_tab_[17] = {0};
  uint8_t  ch_replaced_ = 0;
  uint32_t pseudo_      = 0;
  uint32_t rnd1_        = 0;
  uint32_t rnd2_        = 0;

  void shuffle(uint32_t seed);
  void buildHopTable();
  void encodeChannels(uint8_t *p, size_t *idx);
  void updatePseudo();
  void appendChecksum(uint8_t *p);
};