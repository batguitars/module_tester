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

#include "module_tester/pulse_counter.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

#include <avr/pgmspace.h>
#include <util/atomic.h>

#include "avrlib/string.h"

#include "module_tester/parameter.h"

namespace module_tester {

/* static */
PulseCounterSettings PulseCounter::data_;

/* static */
uint32_t PulseCounter::duration_;

/* static */
uint32_t PulseCounter::period_;

/* static */
uint16_t PulseCounter::num_measurements_;

/* static */
uint32_t PulseCounter::current_duration_;

/* static */
uint32_t PulseCounter::current_period_;

/* static */
uint16_t PulseCounter::current_num_measurements_;

/* static */
uint16_t PulseCounter::latency_;

/* static */
uint16_t PulseCounter::latency_timer_;

/* static */
bool PulseCounter::latency_running_;

/* static */
uint32_t PulseCounter::latency_sum_;

/* static */
uint16_t PulseCounter::latency_count_;

/* static */
uint16_t PulseCounter::latency_missed_;

/* static */
uint16_t PulseCounter::latency_min_;

/* static */
uint16_t PulseCounter::latency_max_;

/* static */
bool PulseCounter::analysis_started_;

/* static */
uint32_t PulseCounter::analysis_sum_;

/* static */
uint32_t PulseCounter::analysis_count_;

/* static */
uint32_t PulseCounter::analysis_min_;

/* static */
uint32_t PulseCounter::analysis_max_;

/* static */
void PulseCounter::Init() {
  latency_ = kNoLatency;
  data_.unit = PULSE_COUNTER_UNIT_HZ;
  data_.duration_unit = PULSE_COUNTER_DURATION_UNIT_DUTY_CYCLE;
}

const prog_uint8_t bpm_divider[] PROGMEM = { 1, 4, 8, 24 };

/* static */
void PulseCounter::PrintPeriod(char* buffer, uint8_t width) {
  if (data_.unit == PULSE_COUNTER_UNIT_SECONDS) {
    float period = (510.0f / F_CPU) * \
        static_cast<float>(current_period_) / \
        static_cast<float>(current_num_measurements_);
    if (current_period_ == 0 || current_num_measurements_ == 0) {
      period = 0.0f;
    }
    if (period < 0.1f) {
      sprintf(buffer, "per.%.2fms", period * 1000.0f);
    } else {
      sprintf(buffer, "per.%.3fs", period);
    }
  } else if (data_.unit == PULSE_COUNTER_UNIT_HZ) {
    float frequency = (F_CPU / 510) * \
        static_cast<float>(current_num_measurements_) / \
        static_cast<float>(current_period_);
    if (current_period_ == 0 || current_num_measurements_ == 0) {
      frequency = 0.0f;
    }
    sprintf(buffer, "freq%.2fHz", frequency);
  } else {
    uint8_t divider = pgm_read_byte(
        bpm_divider + data_.unit - PULSE_COUNTER_UNIT_BPM_1);
    float bpm = 60 * (F_CPU / 510) * \
        static_cast<float>(current_num_measurements_) / \
        static_cast<float>(current_period_) / static_cast<float>(divider);
    if (current_period_ == 0 || current_num_measurements_ == 0) {
      bpm = 0.0f;
    }
    sprintf(buffer, "bpm %.1f @%d", bpm, divider);
  }
  avrlib::AlignRight(buffer + 4, width - 4);
}

/* static */
void PulseCounter::PrintDuration(char* buffer, uint8_t width) {
  if (data_.duration_unit == PULSE_COUNTER_DURATION_UNIT_SECONDS) {
    float duration = (1000.0f * 510.0f / F_CPU) * \
        static_cast<float>(current_duration_) / \
        static_cast<float>(current_num_measurements_);
    if (current_duration_ == 0 || current_num_measurements_ == 0) {
      duration = 0.0f;
    }
    sprintf(buffer, "dur.%4.2fms", duration);
  } else {
    float ratio = 100.0f * static_cast<float>(current_duration_) / \
        static_cast<float>(current_period_);
    if (current_duration_ == 0 || current_num_measurements_ == 0) {
      ratio = 0.0f;
    }
    sprintf(buffer, "duty%.2f%%", ratio);
  }
  avrlib::AlignRight(buffer + 4, width - 4);
}

/* static */
void PulseCounter::RestartAnalysis() {
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    analysis_started_ = false;
    analysis_sum_ = 0;
    analysis_count_ = 0;
    analysis_min_ = 0xffffffff;
    analysis_max_ = 0;
  }
}

/* static */
void PulseCounter::UpdateLatencyStatistics() {
  if (latency_count_ >= kMaxLatencyCount) {
    return;
  }
  ++latency_count_;
  latency_sum_ += latency_;
  if (latency_ < latency_min_) {
    latency_min_ = latency_;
  }
  if (latency_ > latency_max_) {
    latency_max_ = latency_;
  }
}

/* static */
void PulseCounter::RestartLatencyStatistics() {
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    latency_sum_ = 0;
    latency_count_ = 0;
    latency_missed_ = 0;
    latency_min_ = 0xffff;
    latency_max_ = 0;
    // A pulse sent before is not counted.
    latency_running_ = false;
  }
}

static const prog_char latency_names[] PROGMEM = "lastmissavg.min.max.";

/* static */
void PulseCounter::PrintLatency(
    uint8_t line, char* buffer, uint8_t width) {
  uint32_t sum;
  uint16_t count;
  uint16_t missed;
  uint16_t shortest;
  uint16_t longest;
  uint16_t last;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    last = latency_;
    sum = latency_sum_;
    count = latency_count_;
    missed = latency_missed_;
    shortest = latency_min_;
    longest = latency_max_;
  }
  memcpy_P(buffer, latency_names + 4 * line, 4);
  if (line == LATENCY_LINE_MISSED) {
    sprintf_P(buffer + 4, PSTR("%u/%lu"), missed,
        static_cast<uint32_t>(missed) + count);
  } else if (line == LATENCY_LINE_LAST ? last == kNoLatency : !count) {
    strcpy_P(buffer + 4, PSTR("----"));
  } else {
    float value = line == LATENCY_LINE_LAST ?
        last : static_cast<float>(sum) / static_cast<float>(count);
    if (line == LATENCY_LINE_MIN) {
      value = shortest;
    } else if (line == LATENCY_LINE_MAX) {
      value = longest;
    }
    sprintf_P(buffer + 4, PSTR("%.2fms"), (1000.0f * 510.0f / F_CPU) * value);
  }
  avrlib::AlignRight(buffer + 4, width - 4);
}

static const prog_char analysis_names[] PROGMEM =
    "avg.\0  jitter\0min.\0  max.\0  ";

/* static */
void PulseCounter::PrintAnalysis(uint8_t line, char* buffer, uint8_t width) {
  uint32_t sum;
  uint32_t count;
  uint32_t shortest;
  uint32_t longest;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    sum = analysis_sum_;
    count = analysis_count_;
    shortest = analysis_min_;
    longest = analysis_max_;
  }
  strcpy_P(buffer, analysis_names + 7 * line);
  uint8_t length = strlen(buffer);
  if (!count) {
    strcpy_P(buffer + length, PSTR("----"));
  } else {
    const float kMsPerTick = 1000.0f * 510.0f / F_CPU;
    float average = kMsPerTick * static_cast<float>(sum) /
        static_cast<float>(count);
    float value = average;
    if (line == CLOCK_ANALYSIS_LINE_MIN) {
      value = kMsPerTick * static_cast<float>(shortest);
    } else if (line == CLOCK_ANALYSIS_LINE_MAX) {
      value = kMsPerTick * static_cast<float>(longest);
    } else if (line == CLOCK_ANALYSIS_LINE_JITTER) {
      // Difference between the shortest and the longest periods.
      value = kMsPerTick * static_cast<float>(longest - shortest);
    }
    if (line == CLOCK_ANALYSIS_LINE_AVERAGE &&
        data_.unit >= PULSE_COUNTER_UNIT_BPM_1) {
      uint8_t divider = pgm_read_byte(
          bpm_divider + data_.unit - PULSE_COUNTER_UNIT_BPM_1);
      sprintf_P(buffer + length, PSTR("%.2fbpm"), 60000.0f / average / divider);
    } else {
      // The jitter has less room: fewer decimals for long times.
      const prog_char* format = PSTR("%.2fms");
      if (line == CLOCK_ANALYSIS_LINE_JITTER && value >= 999.99f) {
        format = value < 9999.9f ? PSTR("%.1fms") : PSTR("%.0fms");
      }
      sprintf_P(buffer + length, format, value);
    }
  }
  avrlib::AlignRight(buffer + length, width - length);
}

/*extern */
PulseCounter pulse_counter;

}  // namespace module_tester
