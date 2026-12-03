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

#ifndef MODULE_TESTER_PULSE_COUNTER_H_
#define MODULE_TESTER_PULSE_COUNTER_H_

#include "avrlib/base.h"

namespace module_tester {

enum PulseCounterUnit {
  PULSE_COUNTER_UNIT_SECONDS,
  PULSE_COUNTER_UNIT_HZ,
  PULSE_COUNTER_UNIT_BPM_1,
  PULSE_COUNTER_UNIT_BPM_4,
  PULSE_COUNTER_UNIT_BPM_8,
  PULSE_COUNTER_UNIT_BPM_24
};

enum PulseCounterDurationUnit {
  PULSE_COUNTER_DURATION_UNIT_SECONDS,
  PULSE_COUNTER_DURATION_UNIT_DUTY_CYCLE,
};

struct PulseCounterSettings {
  PulseCounterUnit unit;
  PulseCounterDurationUnit duration_unit;
};

// Lines of the clock analysis.
enum ClockAnalysisLine {
  CLOCK_ANALYSIS_LINE_AVERAGE,
  CLOCK_ANALYSIS_LINE_MIN,
  CLOCK_ANALYSIS_LINE_MAX,
  CLOCK_ANALYSIS_LINE_JITTER,
  CLOCK_ANALYSIS_NUM_LINES
};

// Lines of the statistics of the trigger delay.
enum LatencyLine {
  LATENCY_LINE_AVERAGE,
  LATENCY_LINE_MIN,
  LATENCY_LINE_MAX,
  LATENCY_LINE_MISSED,
  LATENCY_NUM_LINES
};

enum PulseCounterParameter {
  PC_PARAMETER_UNIT,
  PC_PARAMETER_DURATION_UNIT,
};

class PulseCounter {
 public:
  PulseCounter() { }
  ~PulseCounter() { }
  
  static void Init();
  static void UpdatePulseMeasurement(uint32_t duration, uint32_t period) {
    duration_ += duration;
    period_ += period;
    ++num_measurements_;
    UpdateAnalysis(period);

    if (period_ > (F_CPU / 510 / 2)) {
      current_duration_ = duration_;
      current_period_ = period_;
      current_num_measurements_ = num_measurements_;
      duration_ = 0;
      period_ = 0;
      num_measurements_ = 0;
    }
  }
  
  static const PulseCounterSettings& data() { return data_; }
  static PulseCounterSettings* mutable_data() { return &data_; }
  
  static void PrintPeriod(char* buffer, uint8_t width);
  static void PrintDuration(char* buffer, uint8_t width);
  static void PrintLatency(char* buffer, uint8_t width);

  // Clock analysis: statistics of all the periods since this was called.
  static void RestartAnalysis();
  static void PrintAnalysis(uint8_t line, char* buffer, uint8_t width);

  // Delay between a rising edge on the gate output and the next one on the
  // gate input. The methods below are called by the DAC interrupt.
  static inline void StartLatencyMeasurement() {
    if (latency_running_) {
      // No answer to the previous pulse.
      OnLatencyMissed();
    }
    latency_timer_ = 0;
    latency_running_ = true;
  }
  static inline void StopLatencyMeasurement() {
    if (latency_running_) {
      latency_ = latency_timer_;
      latency_running_ = false;
      UpdateLatencyStatistics();
    }
  }
  static inline void TickLatencyMeasurement() {
    if (latency_running_ && ++latency_timer_ == kNoLatency) {
      latency_ = kNoLatency;
      latency_running_ = false;
      OnLatencyMissed();
    }
  }

  // Statistics of all the delays since this was called.
  static void RestartLatencyStatistics();
  static void PrintLatencyStatistics(
      uint8_t line, char* buffer, uint8_t width);

 private:
  // The statistics stop at these numbers of pulses: 5 digits for the total. The
  // sum of the delays can't overflow, since they are shorter than 65535.
  static const uint16_t kMaxLatencyCount = 40000;
  static const uint16_t kMaxLatencyMissed = 50000;

  // Inlined, since a call from here makes the DAC interrupt save more registers.
  static inline void OnLatencyMissed() {
    if (latency_missed_ < kMaxLatencyMissed) {
      ++latency_missed_;
    }
  }
  static void UpdateLatencyStatistics() __attribute__((noinline));

  static inline void UpdateAnalysis(uint32_t period) {
    if (!analysis_started_) {
      // The first edge only starts the first period.
      analysis_started_ = true;
      return;
    }
    // Stop before an overflow (30 hours).
    if (analysis_sum_ >= 0xf0000000) {
      return;
    }
    analysis_sum_ += period;
    ++analysis_count_;
    if (period < analysis_min_) {
      analysis_min_ = period;
    }
    if (period > analysis_max_) {
      analysis_max_ = period;
    }
  }

  static PulseCounterSettings data_;
   
  static uint32_t duration_;
  static uint32_t period_;
  static uint16_t num_measurements_;

  static uint32_t current_duration_;
  static uint32_t current_period_;
  static uint16_t current_num_measurements_;

  // In DAC interrupt ticks (25.5us).
  static bool analysis_started_;
  static uint32_t analysis_sum_;
  static uint32_t analysis_count_;
  static uint32_t analysis_min_;
  static uint32_t analysis_max_;

  static const uint16_t kNoLatency = 0xffff;
  static uint16_t latency_;
  static uint16_t latency_timer_;
  static bool latency_running_;

  static uint32_t latency_sum_;
  static uint16_t latency_count_;
  static uint16_t latency_missed_;
  static uint16_t latency_min_;
  static uint16_t latency_max_;
  
  DISALLOW_COPY_AND_ASSIGN(PulseCounter);
};

extern PulseCounter pulse_counter;

}  // namespace module_tester

#endif  // MODULE_TESTER_PULSE_COUNTER_H_
