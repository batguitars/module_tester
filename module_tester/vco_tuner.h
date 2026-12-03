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
// VCO tuning helper: steps the CV output through exact octaves, and measures
// the tracking error of the VCO connected to the audio input.

#ifndef MODULE_TESTER_VCO_TUNER_H_
#define MODULE_TESTER_VCO_TUNER_H_

#include "avrlib/base.h"

namespace module_tester {

// 0V to 4V in 0.5V steps.
static const uint8_t kNumTuningPoints = 9;

enum VcoTunerLine {
  VCO_TUNER_LINE_TUNE,
  VCO_TUNER_LINE_ADJUST,
  VCO_TUNER_LINE_WORST,
  VCO_TUNER_LINE_ENDS,
  VCO_TUNER_LINE_MOVED,
  VCO_TUNER_LINE_DRIFT,
  VCO_TUNER_LINE_DRIFT_PITCH,
  VCO_TUNER_LINE_POINTS,
  VCO_TUNER_NUM_LINES = VCO_TUNER_LINE_POINTS + kNumTuningPoints
};

enum VcoTunerMode {
  VCO_TUNER_OFF,
  // Measures the notes of a scale, again and again.
  VCO_TUNER_TUNE,
  // Follows the pitch of a note.
  VCO_TUNER_DRIFT
};

enum VcoTunerStatus {
  VCO_TUNER_NOT_MEASURED,
  VCO_TUNER_OK,
  VCO_TUNER_NO_SIGNAL,
  VCO_TUNER_UNSTABLE,
  VCO_TUNER_TOO_HIGH
};

class VcoTuner {
 public:
  VcoTuner() { }

  // Starts/stops the function shown on this line, if any.
  static void OnClick(uint8_t line);
  static void Stop();
  static void Tick();

  static inline VcoTunerMode mode() { return mode_; }

  static void Print(uint8_t line, char* buffer, uint8_t width);

 private:
  static void Start(VcoTunerMode mode);
  static void StartMeasurement(uint8_t point);
  static void StartStep(uint8_t step);
  static void OnMeasurement(VcoTunerStatus status, float pitch);
  static void UpdateTuning(VcoTunerStatus status, float pitch);
  static void UpdateDrift(VcoTunerStatus status, float pitch);
  static void Analyze(float drift, uint32_t duration);

  static VcoTunerMode mode_;
  static bool measuring_;
  static uint8_t point_;
  static uint32_t start_time_;
  // Measurements made so far for this note.
  static uint8_t num_readings_;
  static float previous_pitch_;

  // Step 0 is the reference note. The next ones are all the notes, followed by
  // the reference note again, which is also the step 0 of the next pass.
  static uint8_t step_;
  static VcoTunerStatus reference_status_;
  static float reference_;  // In cents above 1Hz.
  static uint32_t reference_time_;
  // Error in cents, for exactly 1V/octave from the reference note.
  static float error_[kNumTuningPoints];
  static uint16_t error_time_[kNumTuningPoints];  // In ms, from the reference.
  static VcoTunerStatus status_[kNumTuningPoints];

  // Results of the last complete pass.
  static bool analyzed_;
  static float scale_error_;  // In cents per volt.
  static float worst_error_;
  static uint8_t worst_point_;
  static float moved_;  // Change of the reference note, in cents.
  static bool ends_valid_;
  static float low_error_;
  static float high_error_;

  static float drift_reference_;
  static float drift_now_;
  static float drift_min_;
  static float drift_max_;
  static bool drift_signal_;
  static uint32_t drift_start_time_;
  static uint16_t drift_seconds_;

  DISALLOW_COPY_AND_ASSIGN(VcoTuner);
};

extern VcoTuner vco_tuner;

}  // namespace module_tester

#endif  // MODULE_TESTER_VCO_TUNER_H_
