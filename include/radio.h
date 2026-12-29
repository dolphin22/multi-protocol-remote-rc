// SPDX-License-Identifier: GPL-3.0-or-later
//
// Thin CC2500 driver. Single-owner, non-thread-safe.

#pragma once

#include <cstdint>
#include <cstddef>

class Radio {
 public:
  // Initialise SPI, reset the chip, program registers. Retries internally.
  bool init();

  // Send one frame on the given channel.
  void send(const uint8_t *p, size_t len, uint8_t channel);

  // Tune FSCTRL0 (signed -127..127).
  void setFreq(int f);
  int  freq() const { return freq_tune_; }

  // Set PATABLE power byte (0x50, 0x97, 0x6E, 0x7F).
  bool setPower(uint8_t p);
  uint8_t power() const { return power_; }

  // Select sync word: Radiolink surface (AB CD) or DumboRC (BA DC).
  void setRadiolink(bool on);
  bool radiolink() const { return radiolink_; }

  // Listen until the next send().
  void startRx();
  // Copy out a pending packet; returns its length or 0.
  size_t readRx(uint8_t *buf, size_t max);

  // Raw radio state / FIFO level.
  uint8_t marcState();
  uint8_t txBytes();

  // Non-blocking health check; reinitialises on wedge. Returns true if OK.
  bool healthy();

 private:
  // CC2500 register addresses and strobes.
  static constexpr uint8_t kSres      = 0x30;
  static constexpr uint8_t kSidle     = 0x36;
  static constexpr uint8_t kSftx      = 0x3B;
  static constexpr uint8_t kStx       = 0x35;
  static constexpr uint8_t kPartnum   = 0x30;
  static constexpr uint8_t kVersion   = 0x31;
  static constexpr uint8_t kMarcstate = 0x35;
  static constexpr uint8_t kTxbytes   = 0x3A;
  static constexpr uint8_t kSync1     = 0x04;
  static constexpr uint8_t kSync0     = 0x05;
  static constexpr uint8_t kFsctrl0   = 0x0C;
  static constexpr uint8_t kPatable   = 0x3E;
  static constexpr uint8_t kFifo      = 0x3F;
  static constexpr uint8_t kRead      = 0xC0;
  static constexpr uint8_t kBurst     = 0x40;
  static constexpr uint8_t kPartnumExpected = 0x80;

  static constexpr uint8_t kInitRegs[39] = {
      0x5B, 0x06, 0x5C, 0x07, 0xAB, 0xCD, 0x40, 0x04, 0x45, 0x00, 0x00, 0x06,
      0x00, 0x5C, 0x62, 0x76, 0x7A, 0x7F, 0x13, 0x23, 0xF8, 0x44, 0x07, 0x30,
      0x18, 0x16, 0x6C, 0x43, 0x40, 0x91, 0x87, 0x6B, 0xF8, 0x56, 0x10, 0xA9,
      0x0A, 0x00, 0x11};

  void csLow();
  void csHigh();
  void strobe(uint8_t c);
  void writeReg(uint8_t a, uint8_t v);
  uint8_t readReg(uint8_t a);
  void writeFifo(const uint8_t *d, size_t len);

  uint8_t sync1() const { return radiolink_ ? 0xAB : 0xBA; }
  void    writeSync();

  bool     radiolink_ = false;
  int      freq_tune_ = 0;
  uint8_t  power_     = 0x50;
  uint32_t last_health_ms_ = 0;
};