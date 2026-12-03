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

#include "module_tester/frequency_counter.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

#include <avr/pgmspace.h>
#include <util/atomic.h>

#include "avrlib/string.h"

#include "module_tester/parameter.h"
#include "module_tester/signal_generator.h"

namespace module_tester {

/* static */
FrequencyCounterSettings FrequencyCounter::data_;

/* static */
uint32_t FrequencyCounter::interval_;

/* static */
uint16_t FrequencyCounter::num_measurements_;

/* static */
uint32_t FrequencyCounter::current_interval_;

/* static */
uint16_t FrequencyCounter::current_num_measurements_;

/* static */
volatile bool FrequencyCounter::overloaded_;

/* static */
volatile bool FrequencyCounter::track_spread_;

/* static */
uint32_t FrequencyCounter::shortest_ = 0xffffffff;

/* static */
uint32_t FrequencyCounter::longest_;

/* static */
uint32_t FrequencyCounter::current_spread_;

/* static */
int16_t FrequencyCounter::stable_note_;

/* static */
int16_t FrequencyCounter::previous_stable_note_;

/* static */
int16_t FrequencyCounter::note_interval_;

/* static */
uint8_t FrequencyCounter::note_acquisition_delay_;

/* static */
void FrequencyCounter::Init() {
  data_.unit = FREQUENCY_COUNTER_UNIT_HZ;
}

/* static */
void FrequencyCounter::PrintUnit(
    uint8_t unit, char* buffer, uint8_t width) {
  if (overloaded_) {
    strcpy_P(buffer, unit == FREQUENCY_COUNTER_UNIT_HZ ? PSTR("freqtoo high") :
        (unit == FREQUENCY_COUNTER_UNIT_MIDI_NOTE ? PSTR("notetoo high") :
         PSTR("int.too high")));
    avrlib::AlignRight(buffer + 4, width - 4);
    return;
  }
  float frequency = F_CPU * static_cast<float>(current_num_measurements_) /
      static_cast<float>(current_interval_);
  if (current_interval_ == 0 || current_num_measurements_ == 0) {
    frequency = 0;
  }
  if (unit == FREQUENCY_COUNTER_UNIT_HZ) {
    // Much faster than printing a float.
    uint32_t value = static_cast<uint32_t>(frequency * 100.0f + 0.5f);
    sprintf_P(buffer, PSTR("freq%lu.%02uHz"),
        value / 100, static_cast<uint16_t>(value % 100));
  } else if (unit == FREQUENCY_COUNTER_UNIT_MIDI_NOTE) {
    char note[4];
    
    float midi_note = 69.0f + (12.0f / 0.69314718f) * logf(frequency / 440.0f);
    // This is slow: keep the output buffers full.
    signal_generator.Render();
    float integral_part = roundf(midi_note);
    int16_t integral_part_int = static_cast<uint16_t>(integral_part);
    if (integral_part_int > 127) {
      integral_part_int = 127;
    } else if (integral_part_int < 0) {
      integral_part_int = 0;
    }
    Parameter::PrintNote(integral_part_int, note);
    int16_t cents = static_cast<int16_t>(100.0 * (midi_note - integral_part));
    if (frequency) {
      sprintf(buffer, "note%s %+d", note, cents);
    } else {
      sprintf(buffer, "note----");
    }
  } else if (unit == FREQUENCY_COUNTER_UNIT_INTERVAL) {
    float midi_note = 69.0f + (12.0f / 0.69314718f) * logf(frequency / 440.0f);
    // This is slow: keep the output buffers full.
    signal_generator.Render();
    int16_t note_integral = static_cast<int16_t>(midi_note * 100.0);
    if (!note_acquisition_delay_) {
      if (stable_note_ > (note_integral + 50)
          || note_integral > (stable_note_ + 50)) {
        note_acquisition_delay_ = 2;
      }
    }
    if (note_acquisition_delay_ > 0) {
      --note_acquisition_delay_;
      if (note_acquisition_delay_ == 0) {
        previous_stable_note_ = stable_note_;
        stable_note_ = note_integral;
        if (stable_note_ > (previous_stable_note_ + 50)) {
          note_interval_ = stable_note_ - previous_stable_note_;
        } else if (previous_stable_note_ > (stable_note_ + 50)) {
          note_interval_ = previous_stable_note_ - stable_note_;
        }
      }
    }
    sprintf_P(buffer, PSTR("int.%d"), note_interval_);
  }
  avrlib::AlignRight(buffer + 4, width - 4);
}

/* static */
void FrequencyCounter::TrackSpread(uint32_t interval) {
  if (interval < shortest_) {
    shortest_ = interval;
  }
  if (interval > longest_) {
    longest_ = interval;
  }
  if (!num_measurements_) {
    // This was the last period of the measurement.
    current_spread_ = longest_ - shortest_;
    shortest_ = 0xffffffff;
    longest_ = 0;
  }
}

/* static */
void FrequencyCounter::Restart() {
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    interval_ = 0;
    num_measurements_ = 0;
    current_interval_ = 0;
    current_num_measurements_ = 0;
    shortest_ = 0xffffffff;
    longest_ = 0;
  }
}

/* static */
float FrequencyCounter::Frequency(bool* steady) {
  uint32_t interval;
  uint32_t spread;
  uint16_t num_measurements;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    interval = current_interval_;
    num_measurements = current_num_measurements_;
    spread = current_spread_;
  }
  if (!interval || !num_measurements) {
    return 0.0f;
  }
  // Within 1/16 of the period (100 cents).
  *steady = spread <= (interval / num_measurements) >> 4;
  return F_CPU * static_cast<float>(num_measurements) /
      static_cast<float>(interval);
}

/*extern */
FrequencyCounter frequency_counter;

}  // namespace module_tester
