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
// Signal generator.

#ifndef MODULE_TESTER_FREQUENCY_COUNTER_H_
#define MODULE_TESTER_FREQUENCY_COUNTER_H_

#include "avrlib/base.h"

namespace module_tester {

enum FrequencyCounterUnit {
  FREQUENCY_COUNTER_UNIT_HZ,
  FREQUENCY_COUNTER_UNIT_MIDI_NOTE,
  FREQUENCY_COUNTER_UNIT_INTERVAL
};

struct FrequencyCounterSettings {
  FrequencyCounterUnit unit;
};

enum FrequencyCounterParameter {
  FC_PARAMETER_UNIT,
};

class FrequencyCounter {
 public:
  FrequencyCounter() { }
  ~FrequencyCounter() { }
  
  static void Init();
  static void UpdateFrequencyMeasurement(uint32_t interval) {
    interval_ += interval;
    ++num_measurements_;

    LongWord w;
    w.value = interval_;
    if (w.words[1] >= (F_CPU / 10) >> 16) {
      current_interval_ = interval_;
      current_num_measurements_ = num_measurements_;
      interval_ = 0;
      num_measurements_ = 0;
    }
  }
  
  static const FrequencyCounterSettings& data() { return data_; }
  static FrequencyCounterSettings* mutable_data() { return &data_; }
  
  static void Print(char* buffer, uint8_t width) {
    PrintUnit(data_.unit, buffer, width);
  }
  // The note or, when it is already shown by Print(), the frequency.
  static void PrintAlternate(char* buffer, uint8_t width) {
    PrintUnit(
        data_.unit == FREQUENCY_COUNTER_UNIT_MIDI_NOTE ?
            FREQUENCY_COUNTER_UNIT_HZ : FREQUENCY_COUNTER_UNIT_MIDI_NOTE,
        buffer, width);
  }

  // Enables the detection of unsteady signals.
  static void set_track_spread(bool track_spread) {
    track_spread_ = track_spread;
  }
  static inline bool track_spread() { return track_spread_; }
  // Called after UpdateFrequencyMeasurement() when this is enabled. Not
  // inlined, so that the interrupt has fewer registers to save.
  static void TrackSpread(uint32_t interval) __attribute__((noinline));

  // Set by the interrupts when the frequency is too high to be measured.
  static inline void set_overloaded(bool overloaded) {
    overloaded_ = overloaded;
    interval_ = current_interval_ = 0;
    num_measurements_ = current_num_measurements_ = 0;
  }
  static inline bool overloaded() { return overloaded_; }
  // Discards the current measurement.
  static void Restart();
  // Returns 0 if there has been no complete measurement since Restart().
  // steady is set to false when the periods are not all similar: noise, missing
  // edges, modulation...
  static float Frequency(bool* steady);

  // Also used by the assembly code of the interrupt.
  static uint32_t interval_;
  static uint32_t current_interval_;
  static uint16_t num_measurements_;
  static uint16_t current_num_measurements_;
  static volatile bool overloaded_;
  static volatile bool track_spread_;

 private:
  static void PrintUnit(uint8_t unit, char* buffer, uint8_t width);

  static FrequencyCounterSettings data_;
  // Shortest and longest periods of the measurement.
  static uint32_t shortest_;
  static uint32_t longest_;
  static uint32_t current_spread_;
  
  static int16_t stable_note_;
  static int16_t previous_stable_note_;
  static int16_t note_interval_;
  static uint8_t note_acquisition_delay_;
  
  DISALLOW_COPY_AND_ASSIGN(FrequencyCounter);
};

extern FrequencyCounter frequency_counter;

}  // namespace module_tester

#endif  // MODULE_TESTER_FREQUENCY_COUNTER_H_
