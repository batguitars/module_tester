// Copyright 2013 Emilie Gillet..
//
// Author: Emilie Gillet (emilie.o.gillet@gmail.com)
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.
//
// -----------------------------------------------------------------------------
//
// Rotary encoder with push switch, with debouncing of all three contacts.
//
// - Each input only changes state once its new level has been seen for a
//   number of consecutive samples, so short glitches and contact bounce are
//   ignored.
// - The A/B lines are decoded with a quadrature state machine. Bounce on one
//   line can only move back and forth between two adjacent states, which
//   cancel out, so it cannot produce extra or reversed steps. One step is
//   reported per full quadrature cycle, when the encoder returns to its rest
//   state (A and B high).
// - A click is reported once per press, as soon as the switch is pressed. The
//   release is debounced for longer, so that bounce can't cause another click.
//
// Read() must be called at a regular rate; the sample counts below assume the
// UI poll rate of ~2.45kHz (0.41ms per sample).

#ifndef MODULE_TESTER_DEBOUNCED_ENCODER_H_
#define MODULE_TESTER_DEBOUNCED_ENCODER_H_

#include <avr/pgmspace.h>

#include "avrlib/base.h"
#include "avrlib/gpio.h"

namespace module_tester {

// A digital input (with pull-up) whose state only changes after the new
// level has been stable for num_samples_low (or num_samples_high, depending on
// the level) consecutive reads.
template<typename Input, uint8_t num_samples_low, uint8_t num_samples_high>
class StableInput {
 public:
  StableInput() { }

  static inline void Init() {
    Input::set_mode(avrlib::DIGITAL_INPUT);
    Input::High();  // Enable pull-up.
    state_ = Input::value() ? 1 : 0;
    count_ = 0;
  }

  // Returns true when the debounced state has just changed.
  static inline bool Read() {
    uint8_t value = Input::value() ? 1 : 0;
    if (value == state_) {
      count_ = 0;
      return false;
    }
    if (++count_ < (value ? num_samples_high : num_samples_low)) {
      return false;
    }
    state_ = value;
    count_ = 0;
    return true;
  }

  static inline uint8_t state() { return state_; }

 private:
  static uint8_t state_;
  static uint8_t count_;

  DISALLOW_COPY_AND_ASSIGN(StableInput);
};

/* static */
template<typename Input, uint8_t num_samples_low, uint8_t num_samples_high>
uint8_t StableInput<Input, num_samples_low, num_samples_high>::state_;

/* static */
template<typename Input, uint8_t num_samples_low, uint8_t num_samples_high>
uint8_t StableInput<Input, num_samples_low, num_samples_high>::count_;

// Quadrature transitions, indexed by (previous state << 2) | new state, where
// state = (A << 1) | B. Clockwise is 11 -> 10 -> 00 -> 01 -> 11. Invalid
// transitions (both lines changing at once) count as 0.
static const prog_int8_t quadrature_table[16] PROGMEM = {
   0, +1, -1,  0,
  -1,  0,  0, +1,
  +1,  0,  0, -1,
   0, -1, +1,  0,
};

// ~1.2ms for the encoder lines: long enough to reject bounce, short enough
// not to miss phases when the encoder is turned quickly.
static const uint8_t kEncoderStableSamples = 3;

// The push switch is pressed after 2 samples (less than 1ms): a worn contact can
// bounce so much that it is never closed for longer, and the press would be
// missed. One sample only could be noise. It is released after ~10ms, so that
// the bounce of a press isn't seen as several clicks.
static const uint8_t kSwitchPressSamples = 2;
static const uint8_t kSwitchReleaseSamples = 25;

static const uint8_t kQuadratureRestState = 3;

template<typename A, typename B, typename Click>
class DebouncedEncoder {
 public:
  typedef StableInput<A, kEncoderStableSamples, kEncoderStableSamples>
      InputA;
  typedef StableInput<B, kEncoderStableSamples, kEncoderStableSamples>
      InputB;
  typedef StableInput<Click, kSwitchPressSamples, kSwitchReleaseSamples>
      InputClick;

  DebouncedEncoder() { }

  static void Init() {
    InputA::Init();
    InputB::Init();
    InputClick::Init();
    quadrature_state_ = (InputA::state() << 1) | InputB::state();
    accumulator_ = 0;
    clicked_ = 0;
  }

  // Returns the increment (-1, 0 or +1) since the last call, and updates the
  // click status.
  static int8_t Read() {
    clicked_ = InputClick::Read() && !InputClick::state();

    bool changed = InputA::Read();
    changed = InputB::Read() || changed;
    if (!changed) {
      return 0;
    }
    uint8_t state = (InputA::state() << 1) | InputB::state();
    accumulator_ += static_cast<int8_t>(pgm_read_byte(
        quadrature_table + ((quadrature_state_ << 2) | state)));
    quadrature_state_ = state;

    int8_t increment = 0;
    if (state == kQuadratureRestState) {
      // Allows one missed phase out of the four in a full cycle.
      if (accumulator_ >= 2) {
        increment = 1;
      } else if (accumulator_ <= -2) {
        increment = -1;
      }
      accumulator_ = 0;
    }
    return increment;
  }

  static inline uint8_t clicked() { return clicked_; }

 private:
  static uint8_t quadrature_state_;
  static int8_t accumulator_;
  static uint8_t clicked_;

  DISALLOW_COPY_AND_ASSIGN(DebouncedEncoder);
};

/* static */
template<typename A, typename B, typename Click>
uint8_t DebouncedEncoder<A, B, Click>::quadrature_state_;

/* static */
template<typename A, typename B, typename Click>
int8_t DebouncedEncoder<A, B, Click>::accumulator_;

/* static */
template<typename A, typename B, typename Click>
uint8_t DebouncedEncoder<A, B, Click>::clicked_;

}  // namespace module_tester

#endif  // MODULE_TESTER_DEBOUNCED_ENCODER_H_
