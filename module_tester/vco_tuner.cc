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
// VCO tuning helper.

#include "module_tester/vco_tuner.h"

#include <math.h>
#include <stdio.h>

#include "avrlib/string.h"
#include "avrlib/time.h"

#include "module_tester/frequency_counter.h"
#include "module_tester/signal_generator.h"

namespace module_tester {

using namespace avrlib;

static const uint16_t kSettlingTimeMs = 300;
static const uint16_t kTimeoutMs = 2000;

/* static */
bool VcoTuner::running_;

/* static */
bool VcoTuner::measuring_;

/* static */
uint8_t VcoTuner::point_;

/* static */
uint32_t VcoTuner::start_time_;

/* static */
float VcoTuner::frequency_[kNumTuningPoints];

/* static */
void VcoTuner::SelectPoint(uint8_t point) {
  point_ = point;
  measuring_ = false;
  start_time_ = milliseconds();
  signal_generator.set_tuning_volts(true, point);
}

/* static */
void VcoTuner::Toggle() {
  if (running_) {
    Stop();
  } else {
    for (uint8_t i = 0; i < kNumTuningPoints; ++i) {
      frequency_[i] = 0.0f;
    }
    running_ = true;
    SelectPoint(0);
  }
}

/* static */
void VcoTuner::Stop() {
  running_ = false;
  signal_generator.set_tuning_volts(false, 0);
}

/* static */
void VcoTuner::Tick() {
  if (!running_) {
    return;
  }
  uint32_t elapsed = milliseconds() - start_time_;
  if (!measuring_) {
    if (elapsed >= kSettlingTimeMs) {
      frequency_counter.Restart();
      measuring_ = true;
    }
    return;
  }
  float frequency = frequency_counter.Frequency();
  if (frequency != 0.0f || elapsed >= kTimeoutMs) {
    frequency_[point_] = frequency;
    SelectPoint(point_ + 1 < kNumTuningPoints ? point_ + 1 : 0);
  }
}

/* static */
void VcoTuner::PrintStatus(char* buffer, uint8_t width) {
  if (running_) {
    sprintf(buffer, "tune%dV", point_);
  } else {
    sprintf(buffer, "tuneoff");
  }
  AlignRight(buffer + 4, width - 4);
}

/* static */
void VcoTuner::PrintResult(uint8_t point, char* buffer, uint8_t width) {
  float f = frequency_[point];
  float reference = frequency_[0];
  if (f == 0.0f || reference == 0.0f) {
    sprintf(buffer, "%dV  ----", point);
  } else if (point == 0) {
    sprintf(buffer, "0V  %.2fHz", f);
  } else {
    // Error relative to exact octaves above the 0V note.
    float cents = (1200.0f / 0.69314718f) * logf(f / reference) -
        1200.0f * point;
    sprintf(buffer, "%dV  %+.1fct", point, cents);
  }
  AlignRight(buffer + 4, width - 4);
}

/* extern */
VcoTuner vco_tuner;

}  // namespace module_tester
