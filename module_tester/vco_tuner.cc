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
#include <string.h>

#include <avr/pgmspace.h>

#include "avrlib/string.h"
#include "avrlib/time.h"

#include "module_tester/frequency_counter.h"
#include "module_tester/signal_generator.h"

namespace module_tester {

using namespace avrlib;

static const uint16_t kSettlingTimeMs = 300;
// Without any signal.
static const uint16_t kTimeoutMs = 2000;
// For a pitch which is never steady.
static const uint16_t kUnstableTimeoutMs = 4000;
static const uint8_t kMaxReadings = 6;
// Between two successive readings of a steady note, in cents.
static const float kReadingTolerance = 5.0f;
static const uint16_t kDriftPeriodMs = 1000;
// 2V, in the center.
static const uint8_t kReferencePoint = 4;
static const uint8_t kLastStep = kNumTuningPoints + 1;
static const uint16_t kMaxDriftSeconds = 59999;  // 999:59
// Fewer notes are not enough to tell how to adjust the VCO.
static const uint8_t kMinAnalysisPoints = 5;
// In cents per volt.
static const float kScaleTolerance = 1.0f;
// The pitch does not follow the CV: less than 10% of 1200 cents per volt.
static const float kNoCvScaleError = -1080.0f;
// Above this, the VCO is not drifting, it is being adjusted.
static const float kMaxMoved = 20.0f;
// As a pitch, this would be exactly 1Hz.
static const float kNoPitch = 0.0f;

/* static */
VcoTunerMode VcoTuner::mode_;

/* static */
bool VcoTuner::measuring_;

/* static */
uint8_t VcoTuner::point_;

/* static */
uint32_t VcoTuner::start_time_;

/* static */
uint8_t VcoTuner::num_readings_;

/* static */
float VcoTuner::previous_pitch_;

/* static */
uint8_t VcoTuner::step_;

/* static */
VcoTunerStatus VcoTuner::reference_status_;

/* static */
float VcoTuner::reference_;

/* static */
uint32_t VcoTuner::reference_time_;

/* static */
float VcoTuner::error_[kNumTuningPoints];

/* static */
uint16_t VcoTuner::error_time_[kNumTuningPoints];

/* static */
VcoTunerStatus VcoTuner::status_[kNumTuningPoints];

/* static */
bool VcoTuner::analyzed_;

/* static */
float VcoTuner::scale_error_;

/* static */
float VcoTuner::worst_error_;

/* static */
uint8_t VcoTuner::worst_point_;

/* static */
float VcoTuner::moved_;

/* static */
bool VcoTuner::ends_valid_;

/* static */
float VcoTuner::low_error_;

/* static */
float VcoTuner::high_error_;

/* static */
float VcoTuner::drift_reference_;

/* static */
float VcoTuner::drift_now_;

/* static */
float VcoTuner::drift_min_;

/* static */
float VcoTuner::drift_max_;

/* static */
bool VcoTuner::drift_signal_;

/* static */
uint32_t VcoTuner::drift_start_time_;

/* static */
uint16_t VcoTuner::drift_seconds_;

// Limits a value in cents to what fits on the screen.
static float Clip(float cents) {
  return cents > 999.0f ? 999.0f : (cents < -999.0f ? -999.0f : cents);
}

/* static */
void VcoTuner::StartMeasurement(uint8_t point) {
  point_ = point;
  measuring_ = false;
  num_readings_ = 0;
  start_time_ = milliseconds();
  signal_generator.set_tuning_level(true, point);
}

/* static */
void VcoTuner::StartStep(uint8_t step) {
  step_ = step;
  StartMeasurement(
      step == 0 || step == kLastStep ? kReferencePoint : step - 1);
}

/* static */
void VcoTuner::Start(VcoTunerMode mode) {
  mode_ = mode;
  frequency_counter.set_track_spread(true);
  if (mode == VCO_TUNER_TUNE) {
    memset(status_, VCO_TUNER_NOT_MEASURED, sizeof(status_));
    reference_status_ = VCO_TUNER_NOT_MEASURED;
    analyzed_ = false;
    StartStep(0);
  } else {
    drift_reference_ = kNoPitch;
    drift_seconds_ = 0;
    drift_signal_ = false;
    StartMeasurement(kReferencePoint);
  }
}

/* static */
void VcoTuner::OnClick(uint8_t line) {
  VcoTunerMode mode;
  if (line == VCO_TUNER_LINE_TUNE) {
    mode = VCO_TUNER_TUNE;
  } else if (line == VCO_TUNER_LINE_DRIFT) {
    mode = VCO_TUNER_DRIFT;
  } else {
    return;
  }
  if (mode_ == mode) {
    Stop();
  } else {
    Start(mode);
  }
}

/* static */
void VcoTuner::Stop() {
  mode_ = VCO_TUNER_OFF;
  frequency_counter.set_track_spread(false);
  signal_generator.set_tuning_level(false, 0);
}

/* static */
void VcoTuner::Tick() {
  if (mode_ == VCO_TUNER_OFF) {
    return;
  }
  uint32_t elapsed = milliseconds() - start_time_;
  if (!measuring_) {
    uint16_t delay = mode_ == VCO_TUNER_DRIFT && drift_reference_ != kNoPitch ?
        kDriftPeriodMs : kSettlingTimeMs;
    if (elapsed >= delay) {
      frequency_counter.Restart();
      measuring_ = true;
      start_time_ = milliseconds();
    }
    return;
  }
  bool steady = false;
  float frequency = frequency_counter.Frequency(&steady);
  if (frequency_counter.overloaded()) {
    OnMeasurement(VCO_TUNER_TOO_HIGH, kNoPitch);
    return;
  }
  if (frequency == 0.0f) {
    if (elapsed >= (num_readings_ ? kUnstableTimeoutMs : kTimeoutMs)) {
      OnMeasurement(VCO_TUNER_NO_SIGNAL, kNoPitch);
    }
    return;
  }
  float pitch = (1200.0f / 0.69314718f) * logf(frequency);
  signal_generator.Render();
  ++num_readings_;
  if (mode_ == VCO_TUNER_DRIFT) {
    OnMeasurement(steady ? VCO_TUNER_OK : VCO_TUNER_UNSTABLE, pitch);
    return;
  }
  // Two successive readings must agree.
  if (steady && previous_pitch_ != kNoPitch && num_readings_ > 1 &&
      fabs(pitch - previous_pitch_) <= kReadingTolerance) {
    OnMeasurement(VCO_TUNER_OK, 0.5f * (pitch + previous_pitch_));
  } else if (num_readings_ >= kMaxReadings || elapsed >= kUnstableTimeoutMs) {
    OnMeasurement(VCO_TUNER_UNSTABLE, kNoPitch);
  } else {
    previous_pitch_ = steady ? pitch : kNoPitch;
    frequency_counter.Restart();
  }
}

/* static */
void VcoTuner::OnMeasurement(VcoTunerStatus status, float pitch) {
  if (mode_ == VCO_TUNER_TUNE) {
    UpdateTuning(status, pitch);
  } else {
    UpdateDrift(status, pitch);
  }
}

/* static */
void VcoTuner::UpdateTuning(VcoTunerStatus status, float pitch) {
  uint32_t now = milliseconds();
  if (step_ == 0 || step_ == kLastStep) {
    reference_status_ = status;
    if (status != VCO_TUNER_OK) {
      // Nothing can be measured without a reference: try again.
      memset(status_, VCO_TUNER_NOT_MEASURED, sizeof(status_));
      analyzed_ = false;
      StartStep(0);
      return;
    }
    if (step_ == kLastStep) {
      Analyze(pitch - reference_, now - reference_time_);
    }
    reference_ = pitch;
    reference_time_ = now;
    StartStep(1);
    return;
  }
  status_[point_] = status;
  error_[point_] = pitch - reference_ -
      600.0f * (static_cast<int8_t>(point_) - kReferencePoint);
  error_time_[point_] = now - reference_time_;
  StartStep(step_ + 1);
}

/* static */
void VcoTuner::Analyze(float drift, uint32_t duration) {
  // Removes the drift during the pass, if it is small enough to be one.
  moved_ = drift;
  if (fabs(drift) > kMaxMoved) {
    drift = 0.0f;
  }
  // Least-squares line through all the notes. This is less sensitive to the
  // resolution of the DAC than the comparison of two notes.
  float n = 0.0f;
  float sum_x = 0.0f;
  float sum_y = 0.0f;
  float sum_xx = 0.0f;
  float sum_xy = 0.0f;
  worst_error_ = 0.0f;
  worst_point_ = kReferencePoint;
  for (uint8_t i = 0; i < kNumTuningPoints; ++i) {
    // All of this takes longer than the output buffers last.
    signal_generator.Render();
    if (status_[i] != VCO_TUNER_OK) {
      continue;
    }
    error_[i] -= drift * error_time_[i] / duration;
    float x = 0.5f * i;
    float y = error_[i];
    if (fabs(y) > fabs(worst_error_)) {
      worst_error_ = y;
      worst_point_ = i;
    }
    n += 1.0f;
    sum_x += x;
    sum_y += y;
    sum_xx += x * x;
    sum_xy += x * y;
  }
  signal_generator.Render();
  analyzed_ = n >= kMinAnalysisPoints;
  if (analyzed_) {
    scale_error_ = (n * sum_xy - sum_x * sum_y) /
        (n * sum_xx - sum_x * sum_x);
  }
  ends_valid_ = status_[0] == VCO_TUNER_OK &&
      status_[kNumTuningPoints - 1] == VCO_TUNER_OK;
  low_error_ = error_[0];
  high_error_ = error_[kNumTuningPoints - 1];
}

/* static */
void VcoTuner::UpdateDrift(VcoTunerStatus status, float pitch) {
  drift_signal_ = status == VCO_TUNER_OK;
  if (drift_signal_) {
    if (drift_reference_ == kNoPitch) {
      drift_reference_ = pitch;
      drift_start_time_ = milliseconds();
      drift_min_ = drift_max_ = 0.0f;
    }
    drift_now_ = pitch - drift_reference_;
    if (drift_now_ < drift_min_) {
      drift_min_ = drift_now_;
    }
    if (drift_now_ > drift_max_) {
      drift_max_ = drift_now_;
    }
  }
  if (drift_reference_ != kNoPitch) {
    uint32_t seconds = (milliseconds() - drift_start_time_) / 1000;
    drift_seconds_ = seconds > kMaxDriftSeconds ? kMaxDriftSeconds : seconds;
  }
  StartMeasurement(kReferencePoint);
}

/* static */
void VcoTuner::Print(uint8_t line, char* buffer, uint8_t width) {
  // Number of characters of the name; the value is aligned to the right.
  uint8_t name_size = 4;
  bool drifting = drift_reference_ != kNoPitch;
  switch (line) {
    case VCO_TUNER_LINE_TUNE:
      // Note being measured, and tracking error in cents per volt.
      name_size = 9;
      if (mode_ == VCO_TUNER_TUNE) {
        sprintf_P(buffer, PSTR("tune %d.%dV"), point_ >> 1, point_ & 1 ? 5 : 0);
      } else {
        strcpy_P(buffer, PSTR("tune off "));
      }
      if (analyzed_) {
        sprintf_P(buffer + name_size, PSTR("%+.1f"), Clip(scale_error_));
      } else {
        strcpy_P(buffer + name_size, PSTR("----"));
      }
      break;

    case VCO_TUNER_LINE_WORST:
      name_size = 5;
      if (analyzed_) {
        // No room for the space with 3 digits.
        sprintf_P(buffer, PSTR("worst%+.0fct%s%d.%dV"), Clip(worst_error_),
            fabs(worst_error_) < 99.0f ? " " : "", worst_point_ >> 1, worst_point_ & 1 ? 5 : 0);
      } else {
        strcpy_P(buffer, PSTR("worst----"));
      }
      break;

    case VCO_TUNER_LINE_ADJUST:
      // What to do, and largest error.
      if (!analyzed_) {
        strcpy_P(buffer,
            reference_status_ == VCO_TUNER_NO_SIGNAL ? PSTR("no signal") :
            (reference_status_ == VCO_TUNER_UNSTABLE ? PSTR("unstable") :
             (reference_status_ == VCO_TUNER_TOO_HIGH ? PSTR("too high") :
              PSTR("----"))));
        return;
      }
      if (scale_error_ < kNoCvScaleError) {
        strcpy_P(buffer, PSTR("no CV?  "));
      } else if (fabs(moved_) > kMaxMoved) {
        strcpy_P(buffer, PSTR("moving  "));
      } else if (scale_error_ > kScaleTolerance) {
        // Too many cents per volt.
        strcpy_P(buffer, PSTR("scale dn"));
      } else if (scale_error_ < -kScaleTolerance) {
        strcpy_P(buffer, PSTR("scale up"));
      } else {
        strcpy_P(buffer, PSTR("scale ok"));
      }
      name_size = 8;
      // No room for the unit with 3 digits.
      if (fabs(worst_error_) < 99.0f) {
        sprintf_P(buffer + 8, PSTR("w%+.0fct"), worst_error_);
      } else {
        sprintf_P(buffer + 8, PSTR("w%+.0f"), Clip(worst_error_));
      }
      break;

    case VCO_TUNER_LINE_ENDS:
      if (analyzed_ && ends_valid_) {
        sprintf_P(buffer, PSTR("ends%+.0f/%+.0fct"),
            Clip(low_error_), Clip(high_error_));
      } else {
        strcpy_P(buffer, PSTR("ends----"));
      }
      break;

    case VCO_TUNER_LINE_MOVED:
      name_size = 5;
      if (analyzed_) {
        sprintf_P(buffer, PSTR("moved%+.1fct"), Clip(moved_));
      } else {
        strcpy_P(buffer, PSTR("moved----"));
      }
      break;

    case VCO_TUNER_LINE_DRIFT:
      name_size = 5;
      if (mode_ != VCO_TUNER_DRIFT && !drifting) {
        strcpy_P(buffer, PSTR("driftoff"));
      } else {
        // The elapsed time remains on the screen after stopping.
        sprintf_P(buffer, PSTR("drift%s%u:%02u"),
            mode_ == VCO_TUNER_DRIFT ? "" : "off ",
            drift_seconds_ / 60, drift_seconds_ % 60);
      }
      break;

    case VCO_TUNER_LINE_DRIFT_PITCH:
      name_size = 6;
      strcpy_P(buffer, PSTR("----  span----"));
      if (drifting) {
        float span = Clip(drift_max_ - drift_min_);
        if (drift_signal_) {
          sprintf_P(buffer, fabs(drift_now_) < 99.0f ? PSTR("%+.1f") :
              PSTR("%+.0f"), Clip(drift_now_));
          AlignLeft(buffer, 6);
        }
        // No room for the decimal with 3 digits.
        sprintf_P(buffer + 6, span < 99.0f ? PSTR("span%5.1f") :
            PSTR("span%5.0f"), span);
      }
      break;

    default:
      {
        uint8_t point = line - VCO_TUNER_LINE_POINTS;
        sprintf_P(buffer, PSTR("%d.%dV----"), point >> 1, point & 1 ? 5 : 0);
        if (point == kReferencePoint) {
          if (reference_status_ == VCO_TUNER_OK) {
            sprintf_P(buffer + 4, PSTR("%.2fHz"),
                expf(reference_ * (0.69314718f / 1200.0f)));
          }
        } else if (status_[point] == VCO_TUNER_OK) {
          // Error relative to exact octaves from the reference note.
          sprintf_P(buffer + 4, PSTR("%+.1fct"), Clip(error_[point]));
        } else if (status_[point] == VCO_TUNER_UNSTABLE) {
          strcpy_P(buffer + 4, PSTR("unstable"));
        } else if (status_[point] == VCO_TUNER_TOO_HIGH) {
          strcpy_P(buffer + 4, PSTR("too high"));
        }
      }
      break;
  }
  AlignRight(buffer + name_size, width - name_size);
}

/* extern */
VcoTuner vco_tuner;

}  // namespace module_tester
