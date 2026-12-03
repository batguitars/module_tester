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
static const uint8_t kNumTuningPoints = 5;

class VcoTuner {
 public:
  VcoTuner() { }

  static void Toggle();
  static void Stop();
  static void Tick();

  static void PrintStatus(char* buffer, uint8_t width);
  static void PrintResult(uint8_t point, char* buffer, uint8_t width);

 private:
  static void SelectPoint(uint8_t point);

  static bool running_;
  static bool measuring_;
  static uint8_t point_;
  static uint32_t start_time_;
  // 0 when there is no measurement.
  static float frequency_[kNumTuningPoints];

  DISALLOW_COPY_AND_ASSIGN(VcoTuner);
};

extern VcoTuner vco_tuner;

}  // namespace module_tester

#endif  // MODULE_TESTER_VCO_TUNER_H_
