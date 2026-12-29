// SPDX-License-Identifier: GPL-3.0-or-later

#include "radio.h"

#include <Arduino.h>
#include <SPI.h>

#include "config.h"

namespace {
const SPISettings kSpiCfg(4000000, MSBFIRST, SPI_MODE0);
}

void Radio::csLow() {
  SPI.beginTransaction(kSpiCfg);
  digitalWrite(pins::kCs, LOW);
}

void Radio::csHigh() {
  digitalWrite(pins::kCs, HIGH);
  SPI.endTransaction();
}

void Radio::strobe(uint8_t c) {
  csLow();
  SPI.transfer(c);
  csHigh();
}

void Radio::writeReg(uint8_t a, uint8_t v) {
  csLow();
  SPI.transfer(a);
  SPI.transfer(v);
  csHigh();
}

uint8_t Radio::readReg(uint8_t a) {
  csLow();
  SPI.transfer(a | kRead);
  uint8_t v = SPI.transfer(0);
  csHigh();
  return v;
}

void Radio::writeFifo(const uint8_t *d, size_t len) {
  csLow();
  SPI.transfer(kFifo | kBurst);
  for (size_t i = 0; i < len; i++) SPI.transfer(d[i]);
  csHigh();
}

bool Radio::init() {
  pinMode(pins::kCs, OUTPUT);
  digitalWrite(pins::kCs, HIGH);

  strobe(kSres);
  delay(2);

  uint8_t part = readReg(kPartnum);
  uint8_t ver  = readReg(kVersion);
  Serial.printf("CC2500 PARTNUM=%02X VERSION=%02X\n", part, ver);
  if (part != kPartnumExpected || ver == 0x00 || ver == 0xFF) return false;

  strobe(kSidle);
  for (uint8_t i = 0; i < 39; i++) writeReg(i, kInitRegs[i]);
  writeSync();
  writeReg(kFsctrl0, (uint8_t)(int8_t)freq_tune_);
  writeReg(kPatable, power_);
  last_health_ms_ = millis();
  return true;
}

void Radio::writeSync() {
  writeReg(kSync1, sync1());
  writeReg(kSync0, radiolink_ ? 0xCD : 0xDC);
}

void Radio::setRadiolink(bool on) {
  radiolink_ = on;
  strobe(kSidle);
  writeSync();
}

void Radio::send(const uint8_t *p, size_t len, uint8_t channel) {
  strobe(kSidle);
  digitalWrite(pins::kRe, LOW);
  digitalWrite(pins::kTe, HIGH);
  writeReg(0x0A, channel);
  strobe(kSftx);
  writeFifo(p, len);
  strobe(kStx);
}

void Radio::startRx() {
  strobe(kSidle);
  strobe(0x3A);  // SFRX
  digitalWrite(pins::kTe, LOW);
  digitalWrite(pins::kRe, HIGH);
  strobe(0x34);  // SRX
}

size_t Radio::readRx(uint8_t *buf, size_t max) {
  uint8_t n = readReg(0x3B) & 0x7F;  // RXBYTES
  if (n == 0 || n > max) return 0;
  csLow();
  SPI.transfer(kFifo | kRead);
  for (uint8_t i = 0; i < n; i++) buf[i] = SPI.transfer(0);
  csHigh();
  return n;
}

void Radio::setFreq(int f) {
  freq_tune_ = constrain(f, -127, 127);
  strobe(kSidle);
  writeReg(kFsctrl0, (uint8_t)(int8_t)freq_tune_);
  Serial.printf("freq=%d\n", freq_tune_);
}

bool Radio::setPower(uint8_t p) {
  if (p != 0x50 && p != 0x97 && p != 0x6E && p != 0x7F) return false;
  power_ = p;
  strobe(kSidle);
  writeReg(kPatable, p);
  Serial.printf("power=%02X\n", p);
  return true;
}

uint8_t Radio::marcState() {
  return readReg(kMarcstate) & 0x1F;
}

uint8_t Radio::txBytes() {
  return readReg(kTxbytes) & 0x7F;
}

bool Radio::healthy() {
  uint32_t now = millis();
  if (now - last_health_ms_ < cfg::kHealthCheckMs) return true;
  last_health_ms_ = now;

  // MARCSTATE 0x00 = SLEEP, 0x11 = RX, 0x13 = TX, 0x01 = IDLE.
  // If we see SLEEP while armed, assume SPI glitch and reinit.
  uint8_t s = marcState();
  // A chip that reset on its own sits in IDLE with default registers.
  if (s == 0x00 || readReg(kSync1) != sync1()) {
    Serial.println("radio: bad state, reinit");
    return init();
  }
  return true;
}