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

// 0V to 4V.
// 0V to 4V in 0.5V steps.
static const uint8_t kNumTuningPoints = 9;

enum VcoTunerLine {
  VCO_TUNER_LINE_TUNE,
  VCO_TUNER_LINE_SCALE,
  VCO_TUNER_LINE_WORST,
  VCO_TUNER_LINE_ADJUST,
  VCO_TUNER_LINE_DRIFT,
  VCO_TUNER_LINE_NOW,
  VCO_TUNER_LINE_SPAN,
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

class VcoTuner {
 public:
  VcoTuner() { }

  // Starts/stops the function shown on this line, if any.
  static void OnClick(uint8_t line);
  static void Stop();
  static void Tick();

  static void Print(uint8_t line, char* buffer, uint8_t width);

 private:
  static void Start(VcoTunerMode mode);
  static void StartMeasurement(uint8_t point);
  static void UpdateTuning(float pitch);
  static void UpdateDrift(float pitch);
  static void Analyze();

  static VcoTunerMode mode_;
  static bool measuring_;
  static uint8_t point_;
  static uint32_t start_time_;
  // Pitch, in cents above 1Hz. 0 when there is no measurement.
  static float pitch_[kNumTuningPoints];

  // Results of the last complete scale.
  static bool analyzed_;
  static float scale_error_;  // In cents per volt.
  static float worst_error_;
  static uint8_t worst_point_;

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
