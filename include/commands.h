// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

class Protocol;
class Radio;
class Inputs;
class ArmState;
class Models;

// Shared runtime state owned by main and passed into command handlers.
struct Runtime {
  Protocol *proto  = nullptr;
  Radio    *radio  = nullptr;
  Inputs   *inputs = nullptr;
  ArmState *arm    = nullptr;
  Models   *models = nullptr;
  uint32_t  board_id = 0;

  bool     use_pots    = false;
  bool     sweeping    = false;
  uint32_t sweep_time  = 0;

  int      cmd_thr     = 0;      // -thr_limit..thr_limit
  int      cmd_st      = 0;      // -100..100
  int      thr_limit   = 30;     // 0..100
  uint32_t thr_time    = 0;

  bool     telem_reset = false;  // model changed: drop old telemetry

  uint32_t frames_sent = 0;
  uint32_t tx_errors   = 0;
};

// Non-blocking line reader; dispatches to command table.
void readSerial(Runtime &rt);

// Advance frequency sweep if active. Call once per loop.
void sweepStep(Runtime &rt);

// Load the active model slot into radio and protocol, then re-arm.
void applyModel(Runtime &rt);

// Helpers used by both command table and loop.
void stopOutputs(Runtime &rt);
void setFreq(Runtime &rt, int f);
uint16_t percentToCh(int pct);