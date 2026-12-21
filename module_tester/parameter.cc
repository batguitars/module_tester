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
// Parameter definitions.

#include "module_tester/parameter.h"

#include <avr/pgmspace.h>
#include <stdio.h>

#include "avrlib/string.h"

#include "module_tester/frequency_counter.h"
#include "module_tester/pulse_counter.h"
#include "module_tester/signal_generator.h"
#include "module_tester/ui.h"

namespace module_tester {

uint8_t Parameter::Increment(
    uint8_t current_value,
    int8_t increment) const {
  int16_t value = current_value;
  uint8_t new_value = current_value;
  value += increment;
  // Larger increments stop at the limits.
  if (value < min_value) {
    value = min_value;
  } else if (value > max_value) {
    value = max_value;
  }
  new_value = static_cast<uint8_t>(value);
  return new_value;
}

static const prog_char note_names[] PROGMEM = " CC# DD# E FF# GG# AA# B";
static const prog_char octaves[] PROGMEM = "-0123456789";

/* static */
void Parameter::PrintNote(uint8_t note, char* buffer) {
  uint8_t octave = 0;
  while (note >= 12) {
    ++octave;
    note -= 12;
  }
  *buffer++ = ResourcesManager::Lookup<char, uint8_t>(
      note_names, note << 1);
  *buffer++ = ResourcesManager::Lookup<char, uint8_t>(
      note_names, 1 + (note << 1));
  *buffer++ = ResourcesManager::Lookup<char, uint8_t>(
      octaves, octave);
  *buffer = '\0';
}

/* static */
void Parameter::PrintVoltage(int16_t centivolts, char* buffer) {
  // Prints, for example, "+2.35V", " 0.00V" or "-5.00V".
  *buffer++ = centivolts > 0 ? '+' : (centivolts < 0 ? '-' : ' ');
  if (centivolts < 0) {
    centivolts = -centivolts;
  }
  uint8_t volts = centivolts / 100;
  uint8_t hundredths = centivolts - volts * 100;
  *buffer++ = '0' + volts;
  *buffer++ = '.';
  *buffer++ = '0' + hundredths / 10;
  *buffer++ = '0' + hundredths % 10;
  *buffer++ = 'V';
  *buffer = '\0';
}

void Parameter::PrintTrim(int16_t trim, char* buffer) {
  // 1/8 code is 0.375mV, or 3.75 tenths of a mV; rounded to the nearest.
  *buffer++ = trim > 0 ? '+' : (trim < 0 ? '-' : ' ');
  if (trim < 0) {
    trim = -trim;
  }
  uint16_t tenths = (static_cast<uint16_t>(trim) * 15 + 2) >> 2;
  sprintf_P(buffer, PSTR("%u.%umV"), tenths / 10, tenths % 10);
}

void Parameter::Format(
    uint8_t value,
    char prefix,
    char* buffer,
    uint8_t width) const {
  ResourcesManager::LoadStringResource(name, buffer, 6);
  AlignLeft(buffer, 6);
  buffer += 7;
  width -= 7;

  buffer[-1] = prefix;
  if (unit == UNIT_INTEGER) {
    UnsafeItoa<int16_t>(value, width, buffer);
  } else if (unit == UNIT_CALIBRATION_TRIM) {
    // The value is unused: the trim of the selected point is in the table.
    PrintTrim(signal_generator.calibration_trim(), buffer);
  } else if (unit == UNIT_CALIBRATION_VOLTAGE) {
    // 0 = -5V, then one point every CV_CALIBRATION_STEP_MV.
    PrintVoltage(
        (static_cast<int16_t>(value) - kCvCalibrationZeroPoint) *
            (CV_CALIBRATION_STEP_MV / 10),
        buffer);
  } else if (unit == UNIT_CV_LEVEL) {
    // 0 = -5V, 100 = 0V, 200 = +5V, in 50mV steps.
    PrintVoltage((static_cast<int16_t>(value) - 100) * 5, buffer);
  } else if (unit == UNIT_NOTE_NAME) {
    buffer[0] = ResourcesManager::Lookup<char, uint8_t>(
        note_names, value << 1);
    buffer[1] = ResourcesManager::Lookup<char, uint8_t>(
        note_names, 1 + (value << 1));
    buffer[2] = '\0';
  } else if (unit == UNIT_5_PERCENT) {
    UnsafeItoa<int16_t>(value * 5, width, buffer);
    strcat(buffer, "%");
  } else if (unit == UNIT_MIDI_CHANNEL) {
    if (value) {
      UnsafeItoa<int16_t>(value, width, buffer);
    } else {
      strcpy_P(buffer, PSTR("all"));
    }
  } else if (unit == UNIT_NOTE_FREQUENCY) {
    if (value >= 9) {
      PrintNote(value - 9 + 12, buffer);
    } else {
      ResourcesManager::LoadStringResource(STR_10HZ + value, buffer, width);
    }
  } else {
    ResourcesManager::LoadStringResource(unit + value, buffer, width);
  }
  AlignRight(buffer - 1, width + 1);
}

void Parameter::FormatUnused(char* buffer, uint8_t width) const {
  ResourcesManager::LoadStringResource(name, buffer, 6);
  AlignLeft(buffer, 6);
  strcpy_P(buffer + 6, PSTR("--"));
  AlignRight(buffer + 6, width - 6);
}

static const prog_Parameter parameters[] PROGMEM = {
  // Same order as GlobalParameter.
  { SG_PRM_CLOCK_TEMPO,
    UNIT_INTEGER, 10, 240,
    STR_TEMPO },

  { SG_PRM_CLOCK_RESOLUTION,
    STR_1_PPQN, CLOCK_RESOLUTION_1_PPQN, CLOCK_RESOLUTION_24_PPQN,
    STR_RESOL_ },

  { SG_PRM_CLOCK_DIVIDER,
    UNIT_INTEGER, 1, 64,
    STR_DIVIDE },

  // Share of each pair of pulses taken by the first one, in %.
  { SG_PRM_CLOCK_SWING,
    UNIT_INTEGER, 50, 75,
    STR_SWING },

  { SG_PRM_CLOCK_PULSE_DURATION,
    STR_1MS, PULSE_DURATION_1_MS, PULSE_DURATION_50_PERCENT,
    STR_PULSE },

  { SG_PRM_CLOCK_MIDI_MODE,
    STR_OFF, 0, 1,
    STR_MIDI },

  // Used by all the MIDI functions; 0 is all channels.
  { SG_PRM_MIDI_CHANNEL,
    UNIT_MIDI_CHANNEL, 0, 16,
    STR_CHAN_ },

  { DOMAIN_SCREENSAVER | SCREENSAVER_SETTING_MODE,
    STR_TEXT, SCREENSAVER_TEXT, SCREENSAVER_OFF,
    STR_SAVER },

  { DOMAIN_SCREENSAVER | SCREENSAVER_SETTING_DELAY,
    STR_1MIN, SCREENSAVER_DELAY_1_MIN, SCREENSAVER_DELAY_1_H,
    STR_DELAY },

  // Not a value: clicking twice on it restores the default settings.
  { SG_PRM_RESET_CONFIRM,
    STR_CLICK, 0, 1,
    STR_RESET },

  { SG_PRM_GATE_PERIOD,
    STR__10MS, PERIOD_10_MS, PERIOD_10_S,
    STR_PERIOD },

  { SG_PRM_GATE_PULSE_DURATION,
    STR_1MS, PULSE_DURATION_1_MS, PULSE_DURATION_50_PERCENT,
    STR_PULSE },

  { SG_PRM_GATE_SOURCE,
    STR___PERIOD, GATE_SOURCE_PERIOD, GATE_SOURCE_MANUAL,
    STR_SOURCE },

  { SG_PRM_GATE_MIDI_MODE,
    STR__OFF, GATE_MIDI_MODE_OFF, GATE_MIDI_MODE_TRIGGER,
    STR_MIDI },

  // Euclidean pattern.
  { SG_PRM_GATE_STEPS,
    UNIT_INTEGER, 1, 32,
    STR_STEPS },

  { SG_PRM_GATE_FILLS,
    UNIT_INTEGER, 0, 32,
    STR_FILLS },

  { SG_PRM_GATE_PROBABILITY,
    UNIT_5_PERCENT, 0, 20,
    STR_PROB_ },

  // Not a value: clicking on it fires the burst. Shares the byte of "reset",
  // which is always 0 on this page.
  { SG_PRM_RESET_CONFIRM,
    STR_CLICK, 0, 1,
    STR_FIRE },

  { SG_PRM_GATE_BURST,
    UNIT_INTEGER, 1, 32,
    STR_BURST },

  { SG_PRM_CV_MODE,
    STR_TRIANGLE, CV_MODE_TRIANGLE_LFO, CV_MODE_WHOLE_TONE_SCALE_ARP,
    STR_MODE },

  // Voltage output in "fixed" mode, -5V to +5V in 50mV steps.
  { SG_PRM_CV_FIXED_LEVEL,
    UNIT_CV_LEVEL, 0, 200,
    STR_LEVEL },

  { SG_PRM_CV_PERIOD,
    STR__10MS, PERIOD_10_MS, PERIOD_10_S,
    STR_PERIOD },

  { SG_PRM_CV_RANGE,
    STR_11V, CV_RANGE_PM_1V, CV_RANGE_0_5V,
    STR_RANGE },

  // 0 is off, then EnvelopeTime + 1.
  { SG_PRM_CV_GLIDE,
    STR______OFF, 0, ENVELOPE_TIME_5_S + 1,
    STR_GLIDE },

  { SG_PRM_CV_MIDI_MODE,
    STR___OFF, CV_MIDI_MODE_OFF, CV_MIDI_MODE_SCALE,
    STR_MIDI },

  { SG_PRM_CV_ROOT,
    UNIT_NOTE_NAME, 0, 11,
    STR_ROOT },

  { SG_PRM_CV_OCTAVES,
    UNIT_INTEGER, 1, 4,
    STR_OCTAVE },

  // Random selection of the notes (or of the voltage, for the LFO shapes).
  { SG_PRM_CV_RANDOM,
    STR_OFF, 0, 1,
    STR_RANDOM },

  { SG_PRM_CV_STEP_SOURCE,
    STR____PERIOD, CV_STEP_SOURCE_PERIOD, CV_STEP_SOURCE_GATE_IN,
    STR_STEP },

  // CV calibration: selected calibration point, -5V to +5V in
  // CV_CALIBRATION_STEP_MV steps.
  { SG_PRM_CV_CAL_POINT,
    UNIT_CALIBRATION_VOLTAGE, 0, kCvCalibrationNumPoints - 1,
    STR_CAL_PT },

  // CV calibration: trim for the selected point. The value is unused (always
  // 128): the UI edits the calibration table directly, in 1/8 DAC codes.
  { SG_PRM_CV_CAL_TRIM,
    UNIT_CALIBRATION_TRIM, 1, 255,
    STR_TRIM },

  { SG_PRM_AUDIO_MODE,
    STR_SAW, AUDIO_MODE_SAW, AUDIO_MODE_NOISE,
    STR_SHAPE },

  { SG_PRM_AUDIO_FREQUENCY,
    UNIT_NOTE_FREQUENCY, 0, 96 + 9, 
    STR_FREQ_ },

  { SG_PRM_AUDIO_LEVEL,
    UNIT_5_PERCENT, 0, 20,
    STR_LEVEL },

  { SG_PRM_AUDIO_SWEEP,
    STR_______OFF, AUDIO_SWEEP_OFF, AUDIO_SWEEP_10_S,
    STR_SWEEP },

  { SG_PRM_AUDIO_MIDI_MODE,
    STR____OFF, AUDIO_MIDI_MODE_OFF, AUDIO_MIDI_MODE_ON,
    STR_MIDI },

  { SG_PRM_AUDIO_ENVELOPE_MODE,
    STR__OFF, AUDIO_ENVELOPE_MODE_OFF, AUDIO_ENVELOPE_MODE_AD,
    STR_ENVEL_ },

  // Attack and decay times, used by the "att/dec" envelope mode.
  { SG_PRM_AUDIO_ATTACK,
    STR__1MS, ENVELOPE_TIME_1_MS, ENVELOPE_TIME_5_S,
    STR_ATTACK },

  { SG_PRM_AUDIO_DECAY,
    STR__1MS, ENVELOPE_TIME_1_MS, ENVELOPE_TIME_5_S,
    STR_DECAY },

  { FC_PARAMETER_UNIT | DOMAIN_FREQUENCY_COUNTER,
    0, FREQUENCY_COUNTER_UNIT_HZ, FREQUENCY_COUNTER_UNIT_INTERVAL,
    0 },

  { PC_PARAMETER_UNIT | DOMAIN_PULSE_COUNTER,
    0, PULSE_COUNTER_UNIT_SECONDS, PULSE_COUNTER_UNIT_BPM_24,
    0 },

  { PC_PARAMETER_DURATION_UNIT | DOMAIN_PULSE_COUNTER,
    0, PULSE_COUNTER_DURATION_UNIT_SECONDS,
    PULSE_COUNTER_DURATION_UNIT_DUTY_CYCLE,
    0 }
};

/* static */
Parameter ParameterManager::cached_definition_;

/* static */
uint8_t ParameterManager::cached_index_ = 0xff;

/* static */
const Parameter& ParameterManager::parameter(uint8_t index) {
  if (index != cached_index_) {
    memcpy_P(&cached_definition_, &parameters[index], sizeof(Parameter));
    cached_index_ = index;
  }
  return cached_definition_;
}

/* static */
void ParameterManager::SetValue(const Parameter& parameter, uint8_t value) {
  if ((parameter.offset & DOMAIN_SCREENSAVER) == DOMAIN_SCREENSAVER) {
    uint8_t* screensaver = &signal_generator.mutable_data()->gate.screensaver;
    if (parameter.offset == (DOMAIN_SCREENSAVER | SCREENSAVER_SETTING_MODE)) {
      *screensaver = (*screensaver & ~kScreensaverModeMask) | value;
    } else {
      *screensaver = (*screensaver & kScreensaverModeMask) |
          (((value + 3) % kNumScreensaverDelays) << kScreensaverDelayShift);
    }
    return;
  }
  uint8_t* bytes = static_cast<uint8_t*>(
      static_cast<void*>(signal_generator.mutable_data()));
  uint8_t offset = parameter.offset;
  if (offset & DOMAIN_FREQUENCY_COUNTER) {
    bytes = static_cast<uint8_t*>(
      static_cast<void*>(frequency_counter.mutable_data()));
  } else if (offset & DOMAIN_PULSE_COUNTER) {
    bytes = static_cast<uint8_t*>(
      static_cast<void*>(pulse_counter.mutable_data()));
  }
  bytes[offset & DOMAIN_OFFSET_MASK] = value;
}

/* static */
uint8_t ParameterManager::GetValue(const Parameter& parameter) {
  if ((parameter.offset & DOMAIN_SCREENSAVER) == DOMAIN_SCREENSAVER) {
    uint8_t screensaver = signal_generator.data().gate.screensaver;
    uint8_t delay = screensaver >> kScreensaverDelayShift;
    if (delay >= kNumScreensaverDelays) {
      // Out of the range of both: AllValid() rejects these settings.
      return 0xff;
    }
    if (parameter.offset == (DOMAIN_SCREENSAVER | SCREENSAVER_SETTING_MODE)) {
      return screensaver & kScreensaverModeMask;
    }
    return (delay + kNumScreensaverDelays - 3) % kNumScreensaverDelays;
  }
  if (parameter.offset & DOMAIN_FREQUENCY_COUNTER) {
    const uint8_t* bytes = static_cast<const uint8_t*>(
      static_cast<const void*>(&frequency_counter.data()));
    return bytes[parameter.offset & DOMAIN_OFFSET_MASK];
  } else if (parameter.offset & DOMAIN_PULSE_COUNTER) {
    const uint8_t* bytes = static_cast<const uint8_t*>(
      static_cast<const void*>(&pulse_counter.data()));
    return bytes[parameter.offset & DOMAIN_OFFSET_MASK];
  } else {
    const uint8_t* bytes = static_cast<const uint8_t*>(
      static_cast<const void*>(&signal_generator.data()));
    return bytes[parameter.offset];
  }
}

/* static */
bool ParameterManager::IsUsed(uint8_t index) {
  const SignalGeneratorSettings& s = signal_generator.data();
  // The period and pulse duration of the gate are always used, by the bursts.
  bool gate_pattern = !s.gate.midi_mode && s.gate_source != GATE_SOURCE_MANUAL;
  bool gate_cv_step = !s.gate.midi_mode &&
      s.gate_source == GATE_SOURCE_CV_STEP;
  bool cv_internal = !s.cv.midi_mode;
  bool cv_quantized = s.cv.midi_mode == CV_MIDI_MODE_SCALE;
  bool cv_lfo = cv_internal && s.cv.mode <= CV_MODE_SINE_LFO;
  bool cv_notes = cv_internal && IsCvScale(s.cv.mode);
  // The gate can follow the steps even if the voltage is constant.
  bool cv_steps = cv_lfo || cv_notes || (cv_internal && gate_cv_step);
  bool audio_pitch = s.audio.mode != AUDIO_MODE_NOISE;

  switch (index) {
    case PRM_CLOCK_TEMPO:
    case PRM_CLOCK_SWING:
      return !s.clock.midi_mode;

    case PRM_GATE_SOURCE:
      return !s.gate.midi_mode;

    case PRM_GATE_STEPS:
    case PRM_GATE_FILLS:
    case PRM_GATE_PROBABILITY:
      return gate_pattern;

    case PRM_CV_MODE:
      return cv_internal || cv_quantized;

    case PRM_CV_FIXED_LEVEL:
      return cv_internal && s.cv.mode == CV_MODE_FIXED;

    case PRM_CV_PERIOD:
      if (s.cv_step_source == CV_STEP_SOURCE_GATE_IN) {
        // The pulses sample the LFO.
        return cv_lfo && !s.cv_random;
      }
      return cv_steps;

    case PRM_CV_RANGE:
      return cv_lfo || (s.cv.midi_mode &&
          s.cv.midi_mode != CV_MIDI_MODE_NOTE && !cv_quantized);

    case PRM_CV_ROOT:
      return cv_notes || (cv_quantized && HasCvScaleTable(s.cv.mode));

    case PRM_CV_OCTAVES:
      return cv_notes && s.cv.mode >= CV_MODE_CHROMATIC_SCALE_ARP;

    case PRM_CV_RANDOM:
      return cv_lfo || cv_notes;

    case PRM_CV_STEP_SOURCE:
      return cv_steps;

    case PRM_SYNTH_FREQUENCY:
      return audio_pitch && !s.audio_sweep &&
          s.audio.midi_mode != AUDIO_MIDI_MODE_NOTE &&
          s.audio.midi_mode != AUDIO_MIDI_MODE_ON;

    case PRM_SYNTH_SWEEP:
      return audio_pitch;

    case PRM_SCREENSAVER_DELAY:
      return (s.gate.screensaver & kScreensaverModeMask) != SCREENSAVER_OFF;

    case PRM_SYNTH_ATTACK:
    case PRM_SYNTH_DECAY:
      return s.audio.envelope_mode == AUDIO_ENVELOPE_MODE_AD;

    default:
      return true;
  }
}

/* static */
bool ParameterManager::AllValid() {
  // Compile-time check that the table matches the GlobalParameter enum.
  typedef char TableSizeCheck[
      sizeof(parameters) / sizeof(Parameter) == PRM_LAST ? 1 : -1];
  for (uint8_t i = 0; i < PRM_LAST; ++i) {
    const Parameter& p = parameter(i);
    uint8_t value = GetValue(p);
    if (value < p.min_value || value > p.max_value) {
      return false;
    }
  }
  return true;
}

/* extern */
ParameterManager parameter_manager;

}  // namespace module_tester
