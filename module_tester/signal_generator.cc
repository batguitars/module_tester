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

#include "module_tester/signal_generator.h"

#include <avr/eeprom.h>
#include <avr/pgmspace.h>

#include "avrlib/gpio.h"
#include "avrlib/op.h"

#include "module_tester/audio_loops.h"
#include "module_tester/resources.h"

namespace module_tester {

using namespace avrlib;

/* static */
SignalGeneratorSettings SignalGenerator::data_;

/* static */
SignalGeneratorState SignalGenerator::state_;

/* static */
uint16_t SignalGenerator::cv_samples_[kCvBlockSize];

/* static */
int16_t SignalGenerator::cv_levels_[kCvBlockSize];

/* static */
int16_t SignalGenerator::cv_dither_level_;

/* static */
uint8_t SignalGenerator::cv_dither_error_;

/* static */
SampleBuffer<AudioBufferSpecs> SignalGenerator::audio_buffer_;

/* static */
SampleBuffer<CvBufferSpecs> SignalGenerator::cv_buffer_;

/* static */
uint16_t SignalGenerator::pitch_bend_;

/* static */
uint8_t SignalGenerator::modulation_;

/* static */
bool SignalGenerator::cv_calibration_mode_;

/* static */
uint8_t SignalGenerator::calibration_write_index_ = 0xff;

/* static */
volatile bool SignalGenerator::test_mode_;

/* static */
bool SignalGenerator::tuning_enabled_;

/* static */
uint8_t SignalGenerator::tuning_half_volts_;

/* static */
uint16_t SignalGenerator::cv_stepped_;

/* static */
int16_t SignalGenerator::cv_calibration_trim_[kCvCalibrationNumPoints];

/* static */
int16_t SignalGenerator::cv_calibration_code_[kCvCalibrationNumPoints];

/* static */
int16_t SignalGenerator::last_note_value_;

/* static */
NoteStack<10> SignalGenerator::note_stack_;

/* extern */
/* static */
int16_t SignalGenerator::cv_calibration_base_[kCvCalibrationNumPoints];

/* static */
int8_t SignalGenerator::dac_correction_;

SignalGenerator signal_generator;

typedef SignalGeneratorSettings PROGMEM prog_SignalGeneratorSettings;

const prog_SignalGeneratorSettings init_settings PROGMEM = {
  120, CLOCK_RESOLUTION_24_PPQN, PULSE_DURATION_5_MS, false,
  PERIOD_1_S, PULSE_DURATION_50_PERCENT, GATE_MIDI_MODE_OFF, 0,
  CV_MODE_TRIANGLE_LFO, PERIOD_1_S, CV_RANGE_PM_5V, CV_MIDI_MODE_OFF,
  AUDIO_MODE_SINE, 69, AUDIO_ENVELOPE_MODE_OFF, AUDIO_MIDI_MODE_OFF,
  kCvCalibrationZeroPoint, 128,
  100,
  ENVELOPE_TIME_10_MS, ENVELOPE_TIME_500_MS,
  false, CV_STEP_SOURCE_PERIOD, 0, 1, 0,
  1, 50,
  GATE_SOURCE_PERIOD, 8, 8, 20, 1,
  AUDIO_SWEEP_OFF, 20,
  0, 0,
};

// CV calibration data, stored in the internal EEPROM.
// The magic number identifies the format of the table, so that data stored
// in another format is not misinterpreted.
//
// The old table, at address 0, has whole-code trims offset by 128: 0xca was
// the old 2-point (offset/scale) calibration; 0xcb is the 0.5V table, 0xcc
// the 0.25V one and 0xcd the 1.0V one. It is still read, when there is no
// new table, but never written, so that older firmware still finds it.
//
// The new table, at address 448 (after the settings, presets and page), has
// 16-bit trims in 1/8 codes: 0xdb, 0xdc and 0xdd for 0.5V, 0.25V and 1.0V.
#if CV_CALIBRATION_STEP_MV == 250
static const uint8_t kOldCalibrationMagic = 0xcc;
static const uint8_t kCalibrationMagic = 0xdc;
#elif CV_CALIBRATION_STEP_MV == 500
static const uint8_t kOldCalibrationMagic = 0xcb;
static const uint8_t kCalibrationMagic = 0xdb;
#else
static const uint8_t kOldCalibrationMagic = 0xcd;
static const uint8_t kCalibrationMagic = 0xdd;
#endif
static uint8_t* const kOldCalibrationEepromAddress = (uint8_t*)(0);
static uint8_t* const kCalibrationEepromAddress = (uint8_t*)(448);

struct OldCvCalibrationStorage {
  uint8_t magic;
  uint8_t trim[kCvCalibrationNumPoints];
};

struct CvCalibrationStorage {
  uint8_t magic;
  int16_t trim[kCvCalibrationNumPoints];
};

// In 1/8 codes: +/-127 codes (+/-381mV), as with the old 8-bit trims.
static const int16_t kCvMaxTrim = 127 * 8;

// The CV sources compute the requested voltage exactly, in 1/4096V (0.24mV)
// "levels", and it is only rounded to a DAC code once, after calibration.
// Calibration points are a power of two levels apart (1024, 2048 or 4096 for
// 0.25V, 0.5V or 1.0V), so finding the segment and the position within it
// needs no division.
//
// DAC codes: 2048 is 0V, and the output is inverted (lower code = higher
// voltage), with 4096 / 12.288V = 333.33 codes per volt. The calibrated codes
// of the points are kept in 1/8 DAC codes.
static const int16_t kCvLevelsPerVolt = 4096;
static const int16_t kCvZeroCodeTimes8 = 2048 * 8;
// Slightly beyond the DAC range (+/-6.144V); the result is clamped anyway.
static const int16_t kCvMaxLevel = 25600;

/* static */
void SignalGenerator::Init() {
  memcpy_P(&data_, &init_settings, sizeof(SignalGeneratorSettings));
  note_stack_.Init();
  pitch_bend_ = 8192;
  modulation_ = 0;
  cv_calibration_mode_ = false;
  state_.gate_step_active = true;
  LoadCalibration();
}

/* static */
void SignalGenerator::UpdateCalibrationCode(uint8_t point) {
  // Nominal code, in 1/8 DAC codes: 2048 - (point - zero) * step * 333.33,
  // so (point - zero) * step_mV * 8 / 3 eighths of a code from 0V, rounded
  // to the nearest 1/8 code. The output is inverted: a positive trim lowers
  // the code. The trim is in 1/8 codes too.
  int32_t offset = static_cast<int32_t>(
      static_cast<int8_t>(point) - kCvCalibrationZeroPoint) *
      (CV_CALIBRATION_STEP_MV * 8);
  offset = (offset + (offset >= 0 ? 1 : -1)) / 3;
  cv_calibration_code_[point] = kCvZeroCodeTimes8 - offset -
      cv_calibration_trim_[point];
}

// Position of a code in the periodic error of the DAC: a triangle with a period
// of 128 codes, from 256 at multiples of 128 codes to 0 halfway.
static inline int16_t DacTriangle(int16_t code_times_8) {
  int16_t x = (code_times_8 & 1023) - 512;
  return (x < 0 ? -x : x) >> 1;
}

// The part of the trim which is needed for the periodic error of the DAC.
/* static */
inline int16_t SignalGenerator::DacCorrection(int16_t code_times_8) {
  return (dac_correction_ * DacTriangle(code_times_8)) >> 8;
}

// The DAC has an error which repeats every 128 codes (0.38V). This is too fast
// for a straight line between two calibration points: it was measured to be
// 11.5mV off, halfway. So the size of this error is estimated from the trims,
// and only the rest of the calibration, which is smooth, is interpolated.
//
// This is a least squares fit on the difference between each trim and its
// neighbours, in which the gain and the offset cancel out.
/* static */
void SignalGenerator::UpdateDacCorrection() {
  static const int16_t kMaxCorrection = 100;
  int32_t xy = 0;
  int32_t xx = 0;
  for (uint8_t i = 1; i < kCvCalibrationNumPoints - 1; ++i) {
    int16_t x = 2 * DacTriangle(cv_calibration_code_[i]) -
        DacTriangle(cv_calibration_code_[i - 1]) -
        DacTriangle(cv_calibration_code_[i + 1]);
    int16_t y = 2 * cv_calibration_trim_[i] -
        cv_calibration_trim_[i - 1] - cv_calibration_trim_[i + 1];
    xy += static_cast<int32_t>(x) * y;
    xx += static_cast<int32_t>(x) * x;
  }
  xx >>= 8;
  int32_t correction = 0;
  // Not reliable when the calibration is not finished.
  if (xx && NumUntrimmedPoints() <= kCvCalibrationNumPoints / 4) {
    correction = xy / xx;
    if (correction > kMaxCorrection) {
      correction = kMaxCorrection;
    } else if (correction < -kMaxCorrection) {
      correction = -kMaxCorrection;
    }
  }
  dac_correction_ = correction;
  for (uint8_t i = 0; i < kCvCalibrationNumPoints; ++i) {
    cv_calibration_base_[i] = cv_calibration_code_[i] +
        DacCorrection(cv_calibration_code_[i]);
  }
}

/* static */
void SignalGenerator::LoadCalibration() {
  CvCalibrationStorage storage;
  eeprom_read_block(&storage, kCalibrationEepromAddress, sizeof(storage));
  bool valid = storage.magic == kCalibrationMagic;
  for (uint8_t i = 0; i < kCvCalibrationNumPoints; ++i) {
    if (storage.trim[i] < -kCvMaxTrim || storage.trim[i] > kCvMaxTrim) {
      valid = false;
    }
  }
  if (!valid) {
    // Converts the old table, if there is one. It is saved in the new format
    // with the next change.
    OldCvCalibrationStorage old;
    eeprom_read_block(&old, kOldCalibrationEepromAddress, sizeof(old));
    valid = old.magic == kOldCalibrationMagic;
    for (uint8_t i = 0; i < kCvCalibrationNumPoints; ++i) {
      if (old.trim[i] == 0) {
        valid = false;
      }
      storage.trim[i] = 8 * (static_cast<int16_t>(old.trim[i]) - 128);
    }
  }
  for (uint8_t i = 0; i < kCvCalibrationNumPoints; ++i) {
    cv_calibration_trim_[i] = valid ? storage.trim[i] : 0;
    UpdateCalibrationCode(i);
  }
  UpdateDacCorrection();
}

/* static */
void SignalGenerator::SaveCalibration() {
  UpdateDacCorrection();
  calibration_write_index_ = 0;
}

/* static */
void SignalGenerator::TickCalibrationSave() {
  static const uint8_t kNumTrimBytes = sizeof(cv_calibration_trim_);
  if (calibration_write_index_ > kNumTrimBytes || !eeprom_is_ready()) {
    return;
  }
  // The magic number comes first, followed by the trims. It is written last,
  // so that an incomplete first table is not valid.
  uint8_t i = calibration_write_index_++;
  // Only writes the bytes which have changed.
  if (i < kNumTrimBytes) {
    eeprom_update_byte(
        kCalibrationEepromAddress + 1 + i,
        reinterpret_cast<const uint8_t*>(cv_calibration_trim_)[i]);
  } else {
    eeprom_update_byte(kCalibrationEepromAddress, kCalibrationMagic);
  }
}

/* static */
uint8_t SignalGenerator::NumUntrimmedPoints() {
  uint8_t n = 0;
  for (uint8_t i = 0; i < kCvCalibrationNumPoints; ++i) {
    if (cv_calibration_trim_[i] == 0) {
      ++n;
    }
  }
  return n;
}

/* static */
void SignalGenerator::ResetSettings() {
  memcpy_P(&data_, &init_settings, sizeof(SignalGeneratorSettings));
  AllNotesOff();
}

/* static */
void SignalGenerator::SyncCalibration() {
  if (data_.cv_calibration.point >= kCvCalibrationNumPoints) {
    data_.cv_calibration.point = kCvCalibrationNumPoints - 1;
  }
}

/* static */
void SignalGenerator::set_calibration_trim(int16_t trim) {
  SyncCalibration();
  uint8_t point = data_.cv_calibration.point;
  if (trim < -kCvMaxTrim) {
    trim = -kCvMaxTrim;
  } else if (trim > kCvMaxTrim) {
    trim = kCvMaxTrim;
  }
  cv_calibration_trim_[point] = trim;
  UpdateCalibrationCode(point);
}

// Periods of the test signals, in CV samples (4 DAC interrupts, or 102us). They
// are known by the cable tester.
static const uint8_t kTestClockPeriod = 98;
static const uint8_t kTestGatePeriod = 66;
static const uint8_t kTestCvPeriod = 140;
// 523Hz, or 74.9 DAC interrupts.
static const uint8_t kTestAudioFrequency = 69;

/* static */
void SignalGenerator::RenderTest() {
  static uint8_t clock = 0;
  static uint8_t gate = 0;
  static uint8_t cv = 0;
  uint16_t bits[kCvBlockSize];
  for (uint8_t i = 0; i < kCvBlockSize; ++i) {
    if (++clock >= kTestClockPeriod) {
      clock = 0;
    }
    if (++gate >= kTestGatePeriod) {
      gate = 0;
    }
    if (++cv >= kTestCvPeriod) {
      cv = 0;
    }
    bits[i] = (clock < kTestClockPeriod / 2 ? 0x8000 : 0) |
        (gate < kTestGatePeriod / 2 ? 0x4000 : 0);
    cv_levels_[i] = (cv < kTestCvPeriod / 2 ? 5 : -5) * kCvLevelsPerVolt;
  }
  CalibrateCv();
  for (uint8_t i = 0; i < kCvBlockSize; ++i) {
    cv_samples_[i] |= bits[i];
  }
}

/* static */
void SignalGenerator::Render() {
  Gpio<PortD, 7>::set_mode(DIGITAL_OUTPUT);

  // Render some audio samples.
  // Audio and CV blocks are interleaved, so that one does not starve the other.
  // The number of passes is limited (it is enough to fill empty buffers), so
  // that the UI still runs when there is not enough CPU time.
  bool busy = true;
  for (uint8_t pass = 0; busy && pass < 4; ++pass) {
    busy = false;
    if (audio_buffer_.writable() >= kAudioBlockSize) {
      busy = true;
      Gpio<PortD, 7>::High();
      uint8_t frequency = data_.audio.frequency;
      if (data_.audio.midi_mode == AUDIO_MIDI_MODE_NOTE ||
          data_.audio.midi_mode == AUDIO_MIDI_MODE_ON) {
        if (note_stack_.size()) {
          state_.last_midi_note = note_stack_.most_recent_note().note;
          if (state_.last_midi_note < 12) {
            state_.last_midi_note = 12;
          } else if (state_.last_midi_note > 108) {
            state_.last_midi_note = 108;
          }
        }
        frequency = state_.last_midi_note + 9 - 12;
      }
      state_.audio_phase_increment = pgm_read_dword(
          lut_audio_phase_increment + frequency);
      state_.audio_midi_note = pgm_read_word(lut_audio_midi_note + frequency);
      if (data_.audio_sweep) {
        UpdateSweep();
      }
      AudioRenderFn render_fn;
      memcpy_P(&render_fn, fn_table_ + data_.audio.mode, sizeof(AudioRenderFn));
      if (test_mode_) {
        state_.audio_phase_increment = pgm_read_dword(
            lut_audio_phase_increment + kTestAudioFrequency);
        render_fn = &SignalGenerator::RenderAudioSine;
      }
      (*render_fn)();
      Gpio<PortD, 7>::Low();
    }

    // Render some CV samples.
    if (cv_buffer_.writable() >= kCvBlockSize) {
      busy = true;
      if (test_mode_) {
        RenderTest();
      } else {
        // The settings don't need to be read every ms.
        static uint8_t num_blocks = 0;
        if (!(num_blocks++ & 3)) {
          UpdateIncrements();
        }
        RenderCv();
        RenderClock();
        RenderGate();
      }
      for (uint8_t i = 0; i < kCvBlockSize; ++i) {
        cv_buffer_.Overwrite(cv_samples_[i]);
      }
    }
  }
}

/* static */
void SignalGenerator::UpdateIncrements() {
  // Clock.
  // The table starts at 40 BPM; slower tempos are read 2 octaves up.
  uint8_t tempo = data_.clock.tempo;
  uint32_t increment = tempo >= 40 ?
      pgm_read_dword(lut_tempo_phase_increment + tempo - 40) :
      pgm_read_dword(lut_tempo_phase_increment + tempo * 4 - 40) >> 2;
  state_.clock_pulse_duration = pgm_read_word(
      lut_pulse_duration + data_.clock.pulse_duration);
  state_.clock_pulse_ratio = pgm_read_word(
      lut_pulse_ratio + data_.clock.pulse_duration);
  switch (data_.clock.resolution) {
    case CLOCK_RESOLUTION_1_PPQN:
      state_.clock_phase_increment = increment >> 3;
      break;
    case CLOCK_RESOLUTION_4_PPQN:
      state_.clock_phase_increment = increment >> 1;
      break;
    case CLOCK_RESOLUTION_8_PPQN:
      state_.clock_phase_increment = increment;
      break;
    case CLOCK_RESOLUTION_24_PPQN:
      state_.clock_phase_increment = (increment << 1) + increment;
      break;
  }
  // The divisions are slow, so they are only done when something has changed.
  static uint32_t cached_increment = 0;
  static uint8_t cached_divider = 0;
  static uint8_t cached_swing = 0;
  increment = state_.clock_phase_increment;
  if (increment != cached_increment ||
      data_.clock_divider != cached_divider ||
      data_.clock_swing != cached_swing) {
    cached_increment = increment;
    cached_divider = data_.clock_divider;
    cached_swing = data_.clock_swing;
    increment /= cached_divider;
    // At most 42M (240 BPM, 24 ppqn) * 50: no overflow.
    state_.clock_swing_increment[0] = increment * 50 / cached_swing;
    state_.clock_swing_increment[1] = increment * 50 / (100 - cached_swing);
  }
  if (data_.clock.midi_mode) {
    if (!state_.clock_pulse_duration) {
      state_.clock_pulse_duration = pgm_read_word(lut_pulse_duration);
    }
    state_.clock_prescaler = pgm_read_word(
        lut_clock_prescaler + data_.clock.resolution);
  }
  
  // Gate.
  state_.gate_phase_increment = pgm_read_dword(
      lut_gate_phase_increment + data_.gate.period);
  state_.gate_pulse_duration = pgm_read_word(
      lut_pulse_duration + data_.gate.pulse_duration);
  state_.gate_pulse_ratio = pgm_read_word(
      lut_pulse_ratio + data_.gate.pulse_duration);
  if (data_.gate.midi_mode && !state_.gate_pulse_duration) {
    state_.gate_pulse_duration = pgm_read_word(lut_pulse_duration);
  }
  
  // CV.
  state_.cv_phase_increment = pgm_read_dword(
      lut_cv_phase_increment + data_.cv.period);
}

// At the end of a pulse, what is left of the phase is a fraction of a sample, at
// the speed of the previous half of the swing: without this, the tempo is a bit too
// fast. The phase is below the previous increment, so there is no overflow. Not
// inline, since this makes the loop below slower.
/* static */
uint32_t __attribute__((noinline)) SignalGenerator::ConvertClockPhase(
    uint32_t phase) {
  uint8_t swing = data_.clock_swing;
  uint8_t other = 100 - swing;
  return state_.clock_swing_half ?
      phase * swing / other : phase * other / swing;
}

/* static */
void SignalGenerator::RenderClock() {
  if (data_.clock.midi_mode) {
    return;
  }
  LongWord clock_phase;
  clock_phase.value = state_.clock_phase;
  uint32_t increment = state_.clock_swing_increment[state_.clock_swing_half];
  for (uint8_t i = 0; i < kCvBlockSize; i++) {
    clock_phase.value += increment;
    if (clock_phase.value < increment) {
      state_.clock_swing_half ^= 1;
      increment = state_.clock_swing_increment[state_.clock_swing_half];
      if (data_.clock_swing != 50) {
        clock_phase.value = ConvertClockPhase(clock_phase.value);
      }
      RaiseClockPulse();
    }
    if (DecreaseClockPulse()) {
      cv_samples_[i] |= 0x8000;
    }
    if (clock_phase.words[1] < state_.clock_pulse_ratio) {
      cv_samples_[i] |= 0x8000;
    }
  }
  state_.clock_phase = clock_phase.value;
}

/* static */
bool SignalGenerator::NextGateStep() {
  // Advances the Euclidean pattern, and returns true if a gate must be sent.
  if (++state_.gate_step >= data_.gate_steps) {
    state_.gate_step = 0;
  }
  bool active = data_.gate_fills >= data_.gate_steps ||
      (static_cast<uint16_t>(state_.gate_step) * data_.gate_fills) %
          data_.gate_steps < data_.gate_fills;
  state_.gate_rng = state_.gate_rng * 1664525L + 1013904223L;
  if (U8U8MulShift8(state_.gate_rng >> 24, 20) >= data_.gate_probability) {
    active = false;
  }
  return active;
}

/* static */
uint16_t SignalGenerator::GatePulseLength(uint32_t interval) {
  // Length of a pulse, in CV samples, given the time between pulses.
  uint16_t length = pgm_read_word(
      lut_pulse_duration + data_.gate.pulse_duration);
  if (!length) {
    uint16_t ratio = pgm_read_word(
        lut_pulse_ratio + data_.gate.pulse_duration);
    if (interval > 100000) {
      interval = 100000;
    }
    length = (interval * ratio) >> 16;
    if (!length) {
      length = 1;
    }
  }
  return length;
}

/* static */
void SignalGenerator::RenderGate() {
  LongWord gate_phase;
  gate_phase.value = state_.gate_phase;
  uint32_t increment = state_.gate_phase_increment;
  uint16_t cv_stepped = cv_stepped_;
  uint16_t pulse = state_.gate_pulse;
  
  for (uint8_t i = 0; i < kCvBlockSize; ++i) {
    if (!data_.gate.midi_mode) {
      if (data_.gate_source == GATE_SOURCE_PERIOD) {
        gate_phase.value += increment;
        if (gate_phase.value < increment) {
          state_.gate_step_active = NextGateStep();
          if (state_.gate_step_active) {
            pulse = state_.gate_pulse_duration;
          }
        }
        if (state_.gate_step_active &&
            gate_phase.words[1] < state_.gate_pulse_ratio) {
          cv_samples_[i] |= 0x4000;
        }
      } else if (data_.gate_source == GATE_SOURCE_CV_STEP) {
        bool stepped = cv_stepped & 1;
        cv_stepped >>= 1;
        if (stepped && NextGateStep()) {
          pulse = GatePulseLength(state_.cv_step_length);
        }
      }
    } else if (data_.gate.midi_mode == GATE_MIDI_MODE_GATE) {
      if (note_stack_.size()) {
        cv_samples_[i] |= 0x4000;
      }
    }
    if (state_.burst_remaining) {
      state_.burst_phase += increment;
      if (state_.burst_phase < increment) {
        pulse = GatePulseLength(0xffffffff / increment);
        --state_.burst_remaining;
      }
    }
    if (pulse) {
      cv_samples_[i] |= 0x4000;
      --pulse;
    }
  }
  state_.gate_pulse = pulse;
  state_.gate_phase = gate_phase.value;
}

// Lowest voltage and span of each CV range, in 1/4096V:
// +/-1V, +/-2V, +/-5V, 0-1V, 0-2V, 0-5V.
const prog_int16_t cv_range_minimum[] PROGMEM = {
    -4096, -8192, -20480, 0, 0, 0 };
const prog_uint16_t cv_range_span[] PROGMEM = {
    8192, 16384, 40960, 4096, 8192, 20480 };
// Semitones of the major, natural minor and pentatonic scales.
const prog_uint8_t major_scale[] PROGMEM = { 0, 2, 4, 5, 7, 9, 11 };
const prog_uint8_t minor_scale[] PROGMEM = { 0, 2, 3, 5, 7, 8, 10 };
const prog_uint8_t major_pentatonic[] PROGMEM = { 0, 2, 4, 7, 9 };
const prog_uint8_t minor_pentatonic[] PROGMEM = { 0, 3, 5, 7, 10 };
const prog_uint8_t harmonic_minor_scale[] PROGMEM = { 0, 2, 3, 5, 7, 8, 11 };
const prog_uint8_t dorian_scale[] PROGMEM = { 0, 2, 3, 5, 7, 9, 10 };
const prog_uint8_t blues_scale[] PROGMEM = { 0, 3, 5, 6, 7, 10 };
const prog_uint8_t whole_tone_scale[] PROGMEM = { 0, 2, 4, 6, 8, 10 };

// 32768 * (1 - exp(-3 / (time * CV block rate))), so that the glide is 95%
// complete after the given time.
const prog_uint16_t glide_coefficient[] PROGMEM = {
    31232, 25673, 14999, 8638, 4649, 1945,
    988, 498, 200, 100, 50, 20 };

// Maximum number of notes per second played by the scales, in 1/65536 of the
// CV sample rate (9.8kHz): 8000 is 1200 notes per second. Going faster takes
// too much CPU time. This slows down scales with more than 11 notes at a period
// of 10ms, and more than 23 notes at 20ms.
static const uint16_t kMaxCvStepRate = 8000;

static const int16_t kCv1V = 1 * kCvLevelsPerVolt;
static const int16_t kCv2V = 2 * kCvLevelsPerVolt;
static const int16_t kCv3V = 3 * kCvLevelsPerVolt;

// Maps a unipolar 16-bit value to the selected CV range.
static inline int16_t ScaleToRange(
    uint16_t value,
    int16_t minimum,
    uint16_t span) {
  return static_cast<int16_t>(
      static_cast<int32_t>(minimum) + U16U16MulShift16(value, span));
}

/* static */
uint8_t SignalGenerator::NumCvSteps() {
  // Number of steps in one period.
  switch (data_.cv.mode) {
    case CV_MODE_1_OCTAVE_ARP:
    case CV_MODE_2_OCTAVE_ARP:
      return 2;
    case CV_MODE_CHROMATIC_SCALE_ARP:
      return 12 * data_.cv_octaves + 1;
    case CV_MODE_MAJOR_SCALE_ARP:
    case CV_MODE_MINOR_SCALE_ARP:
    case CV_MODE_HARMONIC_MINOR_SCALE_ARP:
    case CV_MODE_DORIAN_SCALE_ARP:
      return 7 * data_.cv_octaves + 1;
    case CV_MODE_MAJOR_PENTATONIC_ARP:
    case CV_MODE_MINOR_PENTATONIC_ARP:
      return 5 * data_.cv_octaves + 1;
    case CV_MODE_BLUES_SCALE_ARP:
    case CV_MODE_WHOLE_TONE_SCALE_ARP:
      return 6 * data_.cv_octaves + 1;
    default:
      return 1;
  }
}

/* static */
const prog_uint8_t* SignalGenerator::ScaleTable(uint8_t* size) {
  *size = 7;
  switch (data_.cv.mode) {
    case CV_MODE_MAJOR_SCALE_ARP:
      return major_scale;
    case CV_MODE_MINOR_SCALE_ARP:
      return minor_scale;
    case CV_MODE_MAJOR_PENTATONIC_ARP:
      *size = 5;
      return major_pentatonic;
    case CV_MODE_MINOR_PENTATONIC_ARP:
      *size = 5;
      return minor_pentatonic;
    case CV_MODE_HARMONIC_MINOR_SCALE_ARP:
      return harmonic_minor_scale;
    case CV_MODE_DORIAN_SCALE_ARP:
      return dorian_scale;
    case CV_MODE_BLUES_SCALE_ARP:
      *size = 6;
      return blues_scale;
    case CV_MODE_WHOLE_TONE_SCALE_ARP:
      *size = 6;
      return whole_tone_scale;
    default:
      return NULL;
  }
}

/* static */
int16_t SignalGenerator::QuantizeNote(uint8_t note) {
  uint8_t size;
  const prog_uint8_t* scale = ScaleTable(&size);
  if (!scale) {
    return note;
  }
  // Semitones above the root.
  uint8_t semitone = note + 12 - data_.cv_root;
  while (semitone >= 12) {
    semitone -= 12;
  }
  // From the root to the root of the next octave. The lowest of two notes at
  // the same distance is selected.
  int8_t best = 127;
  uint8_t best_distance = 127;
  for (uint8_t i = 0; i <= size; ++i) {
    int8_t delta = (i == size ? 12 : pgm_read_byte(scale + i)) - semitone;
    uint8_t distance = delta < 0 ? -delta : delta;
    if (distance < best_distance) {
      best_distance = distance;
      best = delta;
    }
  }
  return static_cast<int16_t>(note) + best;
}

/* static */
int16_t SignalGenerator::ScaleLevel(uint8_t step) {
  // Level of a step of the arpeggios and scales.
  uint8_t semitone = data_.cv_root;
  uint8_t size;
  const prog_uint8_t* scale = ScaleTable(&size);
  if (scale) {
    while (step >= size) {
      step -= size;
      semitone += 12;
    }
    semitone += pgm_read_byte(scale + step);
  } else if (data_.cv.mode == CV_MODE_1_OCTAVE_ARP) {
    semitone += step ? 0 : 12;
  } else if (data_.cv.mode == CV_MODE_2_OCTAVE_ARP) {
    semitone += step ? 0 : 24;
  } else {
    semitone += step;
  }
  // 4096 / 12 levels per semitone, rounded.
  // n / 3 is the same as (n * 43691) >> 17 for 16 bits, without a slow division.
  return kCv1V + (U16U16MulShift16(
      static_cast<uint16_t>(semitone) * 1024 + 1, 43691) >> 1);
}

// The only rounding to a DAC code. While the voltage is held, the remainder
// (in 1/8 codes) is carried to the next sample, so the output alternates
// between the two nearest codes and averages to the exact value over 8 CV
// samples (0.8ms): the ripple is 1 code (3mV), at 1.2kHz or above. When the
// voltage changes, the remainder starts again at 1/2 code, as plain rounding.
/* static */
inline uint16_t SignalGenerator::DitherCvCode(
    int16_t code_times_8, uint8_t* error) {
  int16_t x = code_times_8 + *error;
  *error = x & 7;
  int16_t value = x >> 3;
  if (value < 0) {
    value = 0;
  } else if (value > 4095) {
    value = 4095;
  }
  return value;
}

/* static */
void SignalGenerator::OnCvStep(uint8_t i, uint32_t phase) {
  // Sample i of the block is the first one of a step.
  cv_stepped_ |= 1 << i;
  state_.cv_step_length = state_.cv_step_timer + i;
  state_.cv_step_timer = -static_cast<int32_t>(i);
  state_.cv_rng = state_.cv_rng * 1664525L + 1013904223L;
  state_.cv_random_phase = state_.cv_rng;
  state_.cv_held_phase = phase;
}

static inline uint16_t LfoValue(uint8_t mode, LongWord phase)
    __attribute__((always_inline));

// Value of an LFO, from 0 to 65535.
static inline uint16_t LfoValue(uint8_t mode, LongWord phase) {
  uint16_t value = phase.words[1];
  switch (mode) {
    case CV_MODE_TRIANGLE_LFO:
      return (value & 0x8000) ? 65535 - (value << 1) : (value << 1);
    case CV_MODE_SQUARE_LFO:
      return (value & 0x8000) ? 0xffff : 0x000;
    case CV_MODE_RAMP_DOWN_LFO:
      return ~value;
    case CV_MODE_SINE_LFO:
      {
        uint8_t integral = phase.bytes[3];
        uint16_t a = pgm_read_word(lut_sine + integral);
        uint16_t b = pgm_read_word(lut_sine + integral + 1);
        return a + S16U8MulShift8(b - a, phase.bytes[2]);
      }
    default:  // CV_MODE_RAMP_UP_LFO
      return value;
  }
}

// A block of the running LFO. There is one copy of the loop for each shape, so
// that the shape is not selected again for each sample.
template<uint8_t mode>
/* static */
void SignalGenerator::RenderLfo(int16_t minimum, uint16_t span) {
  LongWord phase;
  phase.value = state_.cv_phase;
  uint32_t increment = state_.cv_phase_increment;
  // After the selection of an LFO, the first sample is a new step.
  bool stepped = state_.cv_step != 0;
  state_.cv_step = 0;
  for (uint8_t i = 0; i < kCvBlockSize; ++i) {
    phase.value += increment;
    if (phase.value < increment || stepped) {
      stepped = false;
      OnCvStep(i, phase.value);
    }
    cv_levels_[i] = ScaleToRange(LfoValue(mode, phase), minimum, span);
  }
  state_.cv_phase = phase.value;
}

/* static */
void SignalGenerator::RenderCv() {
  int16_t minimum = pgm_read_word(cv_range_minimum + data_.cv.range);
  uint16_t span = pgm_read_word(cv_range_span + data_.cv.range);
  
  cv_stepped_ = 0;
  if (cv_calibration_mode_) {
    // Hold the output at the calibrated voltage of the selected point.
    int16_t code_times_8 = cv_calibration_code_[data_.cv_calibration.point];
    for (uint8_t i = 0; i < kCvBlockSize; ++i) {
      cv_samples_[i] = DitherCvCode(code_times_8, &cv_dither_error_);
    }
    return;
  } else if (tuning_enabled_) {
    for (uint8_t i = 0; i < kCvBlockSize; ++i) {
      cv_levels_[i] = tuning_half_volts_ * (kCvLevelsPerVolt / 2);
    }
    CalibrateCv();
    return;
  } else if (data_.cv.midi_mode) {
    uint16_t value = 0;
    int16_t level = 0;
    switch (data_.cv.midi_mode) {
      case CV_MIDI_MODE_NOTE:
      case CV_MIDI_MODE_SCALE:
        {
          if (note_stack_.size()) {
            // 1V/octave, with C2 (note 36) at 0V, rounded to 1/4096V.
            int16_t note = note_stack_.most_recent_note().note;
            if (data_.cv.midi_mode == CV_MIDI_MODE_SCALE) {
              note = QuantizeNote(note);
            }
            int32_t x = static_cast<int32_t>(note - 36) * (kCvLevelsPerVolt / 4);
            last_note_value_ = (x + (x >= 0 ? 1 : -1)) / 3;
          }
          level = last_note_value_;
        }
        break;
      case CV_MIDI_MODE_VELOCITY:
        if (note_stack_.size()) {
          value = note_stack_.most_recent_note().velocity << 9;
        } else {
          value = 0;
        }
        break;
      case CV_MIDI_MODE_PITCH_BEND:
        value = pitch_bend_ << 2;
        break;
      case CV_MIDI_MODE_MOD_WHEEL:
        value = modulation_ << 9;
        break;
    }
    if (data_.cv.midi_mode != CV_MIDI_MODE_NOTE &&
        data_.cv.midi_mode != CV_MIDI_MODE_SCALE) {
      level = ScaleToRange(value, minimum, span);
    }
    for (uint8_t i = 0; i < kCvBlockSize; ++i) {
      cv_levels_[i] = level;
    }
  } else {
    uint8_t mode = data_.cv.mode;
    bool is_lfo = mode <= CV_MODE_SINE_LFO;
    bool is_scale = IsCvScale(mode);
    uint8_t num_steps = NumCvSteps();
    bool external = data_.cv_step_source == CV_STEP_SOURCE_GATE_IN;
    bool trigger = false;
    if (external && state_.cv_trigger) {
      trigger = true;
    }
    state_.cv_trigger = 0;
    
    int16_t level = 0;
    if (mode == CV_MODE_C1_NOTE) {
      level = kCv1V;
    } else if (mode == CV_MODE_C3_NOTE) {
      level = kCv3V;
    } else if (mode == CV_MODE_FIXED) {
      // Held at the user-specified voltage, regardless of the range setting.
      // 50mV steps = 204.8 levels, rounded to the nearest level.
      int32_t x = static_cast<int32_t>(
          static_cast<int16_t>(data_.cv_fixed_level) - 100) * kCvLevelsPerVolt;
      level = (x + (x >= 0 ? 10 : -10)) / 20;
    }
    
    // Keep the generator running, so that the sequence depends on when the
    // random mode is enabled.
    state_.cv_rng = state_.cv_rng * 1664525L + 1013904223L;
    if (is_lfo && !external && !data_.cv_random) {
      switch (mode) {
        case CV_MODE_TRIANGLE_LFO:
          RenderLfo<CV_MODE_TRIANGLE_LFO>(minimum, span);
          break;
        case CV_MODE_SQUARE_LFO:
          RenderLfo<CV_MODE_SQUARE_LFO>(minimum, span);
          break;
        case CV_MODE_RAMP_UP_LFO:
          RenderLfo<CV_MODE_RAMP_UP_LFO>(minimum, span);
          break;
        case CV_MODE_RAMP_DOWN_LFO:
          RenderLfo<CV_MODE_RAMP_DOWN_LFO>(minimum, span);
          break;
        default:
          RenderLfo<CV_MODE_SINE_LFO>(minimum, span);
          break;
      }
    } else {
      uint32_t increment = state_.cv_phase_increment;
      if (is_scale) {
        // Limit the note rate: the period is stretched when it has too many notes.
        uint16_t steps_rate = static_cast<uint16_t>(increment >> 16) * num_steps;
        if (steps_rate > kMaxCvStepRate) {
          increment = static_cast<uint32_t>(kMaxCvStepRate / num_steps) << 16;
        }
      }
      LongWord cv_phase;
      cv_phase.value = state_.cv_phase;
      uint8_t previous_step = state_.cv_step;
      for (uint8_t i = 0; i < kCvBlockSize; ++i) {
        cv_phase.value += increment;
      
        // Detect the beginning of a step.
        bool stepped;
        uint8_t step = previous_step;
        if (external) {
          stepped = trigger;
          trigger = false;
          if (stepped) {
            ++step;
          }
          if (step >= num_steps) {
            step = 0;
          }
        } else {
          step = num_steps == 1 ?
              0 : U16U8MulShift8(cv_phase.words[1], num_steps) >> 8;
          stepped = step != previous_step ||
              cv_phase.value < increment;
        }
        previous_step = step;
        if (stepped) {
          OnCvStep(i, cv_phase.value);
        }
      
        if (is_scale) {
          if (stepped || i == 0) {
            if (data_.cv_random) {
              step = U16U16MulShift16(state_.cv_random_phase >> 16, num_steps);
            }
            level = ScaleLevel(step);
          }
        } else if (is_lfo) {
          // Either the running LFO, or a random position, or the LFO sampled by
          // the gate input.
          LongWord position;
          position.value = cv_phase.value;
          if (data_.cv_random) {
            position.value = state_.cv_random_phase;
          } else if (external) {
            position.value = state_.cv_held_phase;
          }
          level = ScaleToRange(LfoValue(mode, position), minimum, span);
        }
        cv_levels_[i] = level;
      }
      state_.cv_phase = cv_phase.value;
      state_.cv_step = previous_step;
    }
    if (state_.cv_step_timer < 100000) {
      state_.cv_step_timer += kCvBlockSize;
    }
  }
  ApplyGlide();
  CalibrateCv();
}

/* static */
void SignalGenerator::ApplyGlide() {
  if (!data_.cv_glide) {
    // Glide from the current voltage when it is enabled.
    state_.cv_glide_level =
        static_cast<int32_t>(cv_levels_[kCvBlockSize - 1]) << 14;
    return;
  }
  // Computed once per block, with a linear ramp within the block.
  uint16_t coefficient = pgm_read_word(glide_coefficient + data_.cv_glide - 1);
  int32_t current = state_.cv_glide_level;
  int16_t start = (current + (1 << 13)) >> 14;
  int32_t target = static_cast<int32_t>(cv_levels_[kCvBlockSize - 1]) << 14;
  // |delta| <= 51200, so the product is below 2^31.
  int32_t delta = (target - current) >> 14;
  current += (delta * static_cast<int32_t>(coefficient)) >> 1;
  state_.cv_glide_level = current;
  int16_t end = (current + (1 << 13)) >> 14;
  int16_t step = ((static_cast<int32_t>(end) - start) *
      (65536 / kCvBlockSize)) >> 16;
  for (uint8_t i = 0; i < kCvBlockSize - 1; ++i) {
    start += step;
    cv_levels_[i] = start;
  }
  cv_levels_[kCvBlockSize - 1] = end;
}

// From +5V, and below -5V: continues the last or the first segment.
/* static */
int16_t SignalGenerator::ExtrapolateCalibration(int16_t level) {
  if (level < -kCvMaxLevel) {
    level = -kCvMaxLevel;
  } else if (level > kCvMaxLevel) {
    level = kCvMaxLevel;
  }
  uint8_t segment = level < 0 ? 0 : kCvCalibrationNumPoints - 2;
  int16_t distance = level - static_cast<int16_t>(
      segment - kCvCalibrationZeroPoint) * (1 << kCvCalibrationSegmentShift);
  int16_t a = cv_calibration_base_[segment];
  int16_t b = cv_calibration_base_[segment + 1];
  return a + ((static_cast<int32_t>(b - a) * distance) >>
      kCvCalibrationSegmentShift);
}

/* static */
void SignalGenerator::CalibrateCv() {
  int16_t code_times_8 = 0;
  // Copies in registers, since loading and storing them takes time.
  int16_t dither_level = cv_dither_level_;
  uint8_t dither_error = cv_dither_error_;
  for (uint8_t i = 0; i < kCvBlockSize; ++i) {
    int16_t level = cv_levels_[i];
    if (level != dither_level) {
      // A new voltage: its first sample is rounded to the nearest code.
      dither_level = level;
      dither_error = 4;
    } else if (i) {
      cv_samples_[i] = DitherCvCode(code_times_8, &dither_error);
      continue;
    }
    // From 0 at -5V.
    uint16_t position = level + kCvCalibrationZeroPoint *
        (1 << kCvCalibrationSegmentShift);
    if (position < (kCvCalibrationNumPoints - 1) *
        (1 << kCvCalibrationSegmentShift)) {
      // Fast path: from -5V to just below +5V. The upper bits are the segment,
      // and the lower bits the position within the segment.
      const int16_t* points = &cv_calibration_base_[
          static_cast<uint8_t>(position >> 8) >>
              (kCvCalibrationSegmentShift - 8)];
      int16_t a = points[0];
      code_times_8 = a + S16U16MulShift16(
          points[1] - a,
          position << (16 - kCvCalibrationSegmentShift));
    } else {
      code_times_8 = ExtrapolateCalibration(level);
    }
    // The correction depends on the corrected code. It changes by 1 code in 10
    // at most, so the second pass is within about 1/8 code.
    int16_t base = code_times_8;
    code_times_8 = base - DacCorrection(base);
    code_times_8 = base - DacCorrection(code_times_8);
    cv_samples_[i] = DitherCvCode(code_times_8, &dither_error);
  }
  cv_dither_level_ = dither_level;
  cv_dither_error_ = dither_error;
}

// 2^32 / (time * block rate), for 1s, 2s, 5s and 10s.
const prog_uint32_t sweep_increment[] PROGMEM = {
    4380867, 2190433, 876173, 438087 };

/* static */
void SignalGenerator::UpdateSweep() {
  // Logarithmic sweep from 20Hz to 10kHz: moves from semitone 3.49 to 111.08
  // (8.8 fixed point) of the table of notes, which starts after 9 fixed
  // frequencies.
  state_.audio_sweep_phase += pgm_read_dword(
      sweep_increment + data_.audio_sweep - 1);
  Word position;
  position.value = 895 + U16U16MulShift16(
      state_.audio_sweep_phase >> 16, 27541);
  uint8_t index = position.bytes[1] + 9;
  uint32_t a = pgm_read_dword(lut_audio_phase_increment + index);
  uint32_t b = pgm_read_dword(lut_audio_phase_increment + index + 1);
  state_.audio_phase_increment = a + ((b - a) >> 8) * position.bytes[0];
  state_.audio_midi_note = pgm_read_word(lut_audio_midi_note + index);
}

// 65536 / (time * block rate), with a block rate of 20MHz / 510 / 40 = 980Hz.
const prog_uint16_t envelope_increment[] PROGMEM = {
    65535, 33423, 13369, 6685, 3342, 1337, 668, 334, 134, 67, 33, 13 };

/* static */
uint16_t SignalGenerator::EnvelopeLevel(uint16_t phase) {
  // Decay curve, from 65520 to 0.
  Word w;
  w.value = phase;
  uint16_t a = pgm_read_word(lut_envelope + w.bytes[1]);
  uint16_t b = pgm_read_word(lut_envelope + w.bytes[1] + 1);
  return (a + S16U8MulShift8(b - a, w.bytes[0])) << 4;
}

/* static */
void SignalGenerator::UpdateAdEnvelope(bool trigger) {
  // Called once per audio block. Computes the level reached at the end of the
  // block.
  uint16_t level = state_.ad_level;
  if (trigger) {
    // The attack restarts from the current level, to avoid clicks.
    state_.ad_stage = AD_STAGE_ATTACK;
  }
  if (state_.ad_stage == AD_STAGE_ATTACK) {
    // Linear attack.
    uint16_t increment = pgm_read_word(envelope_increment + data_.audio_attack);
    level += increment;
    if (level < increment) {
      level = 65535;
    }
    if (level == 65535) {
      state_.ad_stage = AD_STAGE_DECAY;
      state_.ad_decay_phase = 0;
    }
  } else if (state_.ad_stage == AD_STAGE_DECAY) {
    // Same decay curve as the "trigger" mode.
    uint16_t increment = pgm_read_word(envelope_increment + data_.audio_decay);
    Word phase;
    phase.value = state_.ad_decay_phase + increment;
    if (phase.value < increment || phase.value == 65535) {
      level = 0;
      state_.ad_stage = AD_STAGE_IDLE;
    } else {
      level = EnvelopeLevel(phase.value);
    }
    state_.ad_decay_phase = phase.value;
  }
  state_.ad_level = level;
}

/* static */
void SignalGenerator::PrepareAmplitude() {
  // Called once per audio block. Prepares the amplitude ramp followed by the
  // render functions: doing this for each sample takes too much time.
  bool trigger = state_.trigger_count != 0;
  if (trigger) {
    state_.trigger_count = 0;
    state_.audio_envelope_phase = 0;
  }
  bool noise = data_.audio.mode == AUDIO_MODE_NOISE;
  // Amplitude at both ends of the block, as 12.4 fixed point.
  uint16_t start;
  uint16_t end;
  if (data_.audio.envelope_mode == AUDIO_ENVELOPE_MODE_AD) {
    start = state_.ad_level;
    UpdateAdEnvelope(trigger);
    end = state_.ad_level;
    if (noise) {
      // Noise is quieter.
      start >>= 3;
      end >>= 3;
    }
  } else if (data_.audio.envelope_mode == AUDIO_ENVELOPE_MODE_TRIGGER) {
    uint16_t phase = state_.audio_envelope_phase;
    start = EnvelopeLevel(phase);
    phase += 4 * kAudioBlockSize;
    if (phase < 4 * kAudioBlockSize) {
      phase = 0xffff;
    }
    end = EnvelopeLevel(phase);
    state_.audio_envelope_phase = phase;
  } else {
    bool on = true;
    if (data_.audio.midi_mode == AUDIO_MIDI_MODE_ON ||
        data_.audio.midi_mode == AUDIO_MIDI_MODE_GATE) {
      on = note_stack_.size();
    } else if (data_.audio.envelope_mode == AUDIO_ENVELOPE_MODE_GATE) {
      on = state_.gate_state;
    }
    start = end = on ? (noise ? 512 << 4 : 4095 << 4) : 0;
  }
  if (test_mode_) {
    start = end = 4095 << 4;
  } else if (data_.audio_level < 20) {
    uint16_t gain = static_cast<uint16_t>(data_.audio_level) * 3276;
    start = U16U16MulShift16(start, gain);
    end = U16U16MulShift16(end, gain);
  }
  // 16.16 fixed point, updated for each group of 4 samples: the difference, times
  // 4096 / 10 groups. 6553 / 16 = 409.56 is rounded down, so that the ramp never
  // goes past the end: this is much faster than a division.
  LongWord amplitude;
  amplitude.value = static_cast<uint32_t>(start) << 12;
  int32_t increment;
  if (end >= start) {
    increment = (static_cast<uint32_t>(end - start) * 6553) >> 4;
  } else {
    increment = -static_cast<int32_t>(
        (static_cast<uint32_t>(start - end) * 6553) >> 4);
  }
  // The render functions find the amplitude in the first sample of each group.
  for (uint8_t i = 0; i < kAudioBlockSize; i += 4) {
    amplitude.value += increment;
    audio_buffer_.Poke(i, amplitude.words[1]);
  }
}

// Number of groups of 4 samples which can be rendered at once, up to the end of
// the buffer. The sizes of the block and of the buffer are multiples of 4, so a
// group is never split.
/* static */
inline uint8_t SignalGenerator::NumAudioGroups(uint8_t num_samples) {
  uint8_t available = audio_buffer_.until_end();
  return (num_samples < available ? num_samples : available) >> 2;
}

/* static */
void SignalGenerator::RenderAudioBandLimited() {
  int8_t note = state_.audio_midi_note;
  if (note < 12) {
    note = 12;
  }
  uint8_t balance_index = U8Swap4(note - 12);
  uint8_t gain_2 = balance_index & 0xf0;
  uint8_t gain_1 = ~gain_2;
  uint8_t wave_index = balance_index & 0xf;
  uint8_t base_resource_id = data_.audio.mode == AUDIO_MODE_SAW ?
      WAV_BANDLIMITED_SAW_0 :
      (data_.audio.mode == AUDIO_MODE_SQUARE ? WAV_BANDLIMITED_SQUARE_0  : 
      WAV_BANDLIMITED_TRIANGLE_0);

  const prog_uint8_t* wave_1 = waveform_table[base_resource_id + wave_index];
  wave_index = U8AddClip(wave_index, 1, 6);
  const prog_uint8_t* wave_2 = waveform_table[base_resource_id + wave_index];
  
  uint32_t phase = state_.audio_phase;
  uint32_t increment = state_.audio_phase_increment;
  
  PrepareAmplitude();
  uint8_t num_groups;
  for (uint8_t i = 0; i < kAudioBlockSize; i += 4 * num_groups) {
    num_groups = NumAudioGroups(kAudioBlockSize - i);
    RenderWaves(audio_buffer_.write_position(), &phase, increment,
                wave_1, wave_2, gain_1, gain_2, num_groups);
    audio_buffer_.Commit(4 * num_groups);
  }
  state_.audio_phase = phase;
}

/* static */
void SignalGenerator::RenderAudioNoise() {
  uint32_t phase = state_.audio_phase;
  
  PrepareAmplitude();
  uint8_t num_groups;
  for (uint8_t i = 0; i < kAudioBlockSize; i += 4 * num_groups) {
    num_groups = NumAudioGroups(kAudioBlockSize - i);
    RenderNoise(audio_buffer_.write_position(), &phase, num_groups);
    audio_buffer_.Commit(4 * num_groups);
  }
  state_.audio_phase = phase;
}

/* static */
void SignalGenerator::RenderAudioSine() {
  uint32_t phase = state_.audio_phase;
  uint32_t increment = state_.audio_phase_increment;
  
  PrepareAmplitude();
  uint8_t num_groups;
  for (uint8_t i = 0; i < kAudioBlockSize; i += 4 * num_groups) {
    num_groups = NumAudioGroups(kAudioBlockSize - i);
    RenderSine(audio_buffer_.write_position(), &phase, increment,
               lut_sine, num_groups);
    audio_buffer_.Commit(4 * num_groups);
  }
  state_.audio_phase = phase;
}

/* static */
void SignalGenerator::NoteOn(uint8_t note, uint8_t velocity) {
  note_stack_.NoteOn(note, velocity);
  if (data_.gate.midi_mode == GATE_MIDI_MODE_TRIGGER) {
    state_.gate_pulse = state_.gate_pulse_duration;
  }
  if (data_.audio.envelope_mode == AUDIO_ENVELOPE_MODE_AD &&
      (data_.audio.midi_mode == AUDIO_MIDI_MODE_GATE ||
       data_.audio.midi_mode == AUDIO_MIDI_MODE_ON)) {
    ++state_.trigger_count;
  }
}

/* static */
void SignalGenerator::NoteOff(uint8_t note) {
  note_stack_.NoteOff(note);
}

/* static */
void SignalGenerator::AllSoundOff() {
  AllNotesOff();
  state_.gate_pulse = 0;
  state_.burst_remaining = 0;
  state_.ad_stage = AD_STAGE_IDLE;
  state_.ad_level = 0;
  state_.audio_envelope_phase = 0xffff;
}


/* static */
const SignalGenerator::AudioRenderFn SignalGenerator::fn_table_[] PROGMEM = {
  &SignalGenerator::RenderAudioBandLimited,
  &SignalGenerator::RenderAudioBandLimited,
  &SignalGenerator::RenderAudioBandLimited,
  &SignalGenerator::RenderAudioSine,
  &SignalGenerator::RenderAudioNoise,
  &SignalGenerator::RenderAudioSine,
};

}  // namespace module_tester
