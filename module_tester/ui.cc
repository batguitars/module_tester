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
// User interface.

#include "module_tester/ui.h"

#include <stdio.h>
#include <string.h>

#include <avr/pgmspace.h>

#include "avrlib/string.h"
#include "avrlib/time.h"

#include "module_tester/cable_tester.h"
#include "module_tester/display.h"
#include "module_tester/frequency_counter.h"
#include "module_tester/midi_monitor.h"
#include "module_tester/parameter.h"
#include "module_tester/pulse_counter.h"
#include "module_tester/settings_storage.h"
#include "module_tester/signal_generator.h"
#include "module_tester/vco_tuner.h"
// Written by the makefile.
#include "version.h"

namespace module_tester {

static const uint16_t kTitleDurationMs = 700;
static const uint16_t kBootScreenDurationMs = 1500;
// How long the screen can wait for the output buffers.
static const uint16_t kMaxDrawDelayMs = 100;
// The sub-pages which are only passed through are not saved.
static const uint16_t kSavePageDelayMs = 2000;
// Time without any button or encoder event before the screensaver starts, in
// minutes, for each value stored in the byte (see ScreensaverDelay).
static const prog_uint8_t screensaver_delay_minutes[kNumScreensaverDelays]
    PROGMEM = { 10, 30, 60, 1, 2, 5 };
// The text of the screensaver moves by one column each time.
static const uint16_t kScreensaverTextStepMs = 1000;
// The wave of the animation moves by one column each time.
static const uint16_t kScreensaverAnimationStepMs = 150;
static const uint16_t kScreensaverRedrawMs = 50;

// Height of each column of the wave, 0 to 5: one period of a sine.
static const prog_uint8_t screensaver_wave[kLcdWidth] PROGMEM = {
  3, 4, 5, 5, 5, 5, 4, 3, 2, 1, 0, 0, 0, 0, 1, 2
};
// The three heights of each line.
static const prog_char screensaver_wave_characters[] PROGMEM = "_-'";

static const prog_SubPageInfo sub_pages[UI_SUB_PAGE_LAST] PROGMEM = {
  { UI_PAGE_CLOCK_OUT, 5, PRM_CLOCK_TEMPO, "CLOCK" },
  { UI_PAGE_CLOCK_OUT, 5, PRM_CLOCK_MIDI_MODE, "SETUP" },

  { UI_PAGE_CLOCK_OUT, PRESETS_NUM_LINES, 0, "PRESETS" },

  { UI_PAGE_GATE_OUT, 4, PRM_GATE_PERIOD, "GATE" },
  { UI_PAGE_GATE_OUT, 3, PRM_GATE_STEPS, "PATTERN" },
  { UI_PAGE_GATE_OUT, 2, PRM_GATE_FIRE, "BURST" },

  { UI_PAGE_CV_OUT, 6, PRM_CV_MODE, "CV" },
  { UI_PAGE_CV_OUT, 4, PRM_CV_ROOT, "NOTES" },
  // The first line is the calibration guide, which is not a parameter.
  { UI_PAGE_CV_OUT, 3, PRM_CV_CAL_POINT - 1, "CALIBRATE" },

  { UI_PAGE_AUDIO_OUT, 5, PRM_SYNTH_MODE, "AUDIO" },
  { UI_PAGE_AUDIO_OUT, 3, PRM_SYNTH_ENVELOPE, "ENVELOPE" },

  { UI_PAGE_AUDIO_IN, 2, PRM_FREQUENCY_COUNTER_UNIT, "FREQUENCY" },
  { UI_PAGE_AUDIO_IN, VCO_TUNER_LINE_DRIFT - VCO_TUNER_LINE_TUNE, 0,
    "TUNER" },
  { UI_PAGE_AUDIO_IN, kNumTuningPoints, 0, "POINTS" },
  { UI_PAGE_AUDIO_IN, VCO_TUNER_LINE_POINTS - VCO_TUNER_LINE_DRIFT, 0,
    "DRIFT" },

  { UI_PAGE_GATE_IN, 2, PRM_PULSE_COUNTER_UNIT, "PULSE" },
  { UI_PAGE_GATE_IN, CLOCK_ANALYSIS_NUM_LINES, 0, "CLOCK IN" },
  { UI_PAGE_GATE_IN, LATENCY_NUM_LINES, 0, "DELAY" },
  { UI_PAGE_GATE_IN, CABLE_TESTER_NUM_LINES, 0, "CABLE TEST" },
  { UI_PAGE_GATE_IN, MIDI_MONITOR_NUM_LINES, 0, "MIDI IN" },
};

static inline uint8_t SubPageToPage(uint8_t sub_page) {
  return pgm_read_byte(&sub_pages[sub_page].page);
}

static uint8_t FirstSubPage(uint8_t page) {
  uint8_t sub_page = 0;
  while (SubPageToPage(sub_page) != page) {
    ++sub_page;
  }
  return sub_page;
}

/* <static> */
uint8_t Ui::cycle_;
bool Ui::editing_;
uint8_t Ui::guide_step_;
uint8_t Ui::sub_page_;
uint8_t Ui::preset_;
uint8_t Ui::previous_value_;
int16_t Ui::previous_trim_;
uint32_t Ui::sub_page_time_;
uint8_t Ui::preset_message_;
uint8_t Ui::page_sub_page_[kNumPages];
int8_t Ui::sub_page_active_control_[UI_SUB_PAGE_LAST];
int8_t Ui::sub_page_scrolling_[UI_SUB_PAGE_LAST];
const prog_char* Ui::message_;
bool Ui::title_visible_;
uint32_t Ui::title_time_;
bool Ui::boot_screen_visible_;
bool Ui::screensaver_visible_;
uint32_t Ui::input_time_;
bool Ui::gate_;
UiPage Ui::page_;
SubPageInfo Ui::page_info_;
int8_t Ui::active_control_;
int8_t Ui::scrolling_;
Encoder Ui::encoder_;
Switches Ui::switches_;
Leds Ui::leds_;
EventQueue<8> Ui::queue_;
/* </static> */

/* extern */
Ui ui;

/* static */
void Ui::Init() {
  encoder_.Init();
  switches_.Init();
  leds_.Init();
  lcd.Init();
  display.Init();
  for (uint8_t i = 0; i < kNumPages; ++i) {
    page_sub_page_[i] = FirstSubPage(i);
  }
  pulse_counter.RestartAnalysis();
  pulse_counter.RestartLatencyStatistics();
  uint8_t sub_page = settings_storage.LoadPage();
  ChangeSubPage(
      sub_page < UI_SUB_PAGE_LAST ? sub_page : UI_SUB_PAGE_CLOCK);
  boot_screen_visible_ = true;
  input_time_ = milliseconds();
  display.Clear();
  lcd.SetCustomCharMapRes(&chr_special_characters[0], 7, 1);
  RedrawScreen();
}

/* static */
void Ui::CancelReset() {
  signal_generator.mutable_data()->reset_confirm = 0;
  preset_message_ = PRESET_MESSAGE_NONE;
}

/* static */
void Ui::OnPresetsClick() {
  if (active_control_ == PRESETS_LINE_LOAD) {
    if (settings_storage.preset_used(preset_)) {
      settings_storage.RequestLoadPreset(preset_);
      preset_message_ = PRESET_MESSAGE_LOADED;
    } else {
      preset_message_ = PRESET_MESSAGE_EMPTY;
    }
  } else if (settings_storage.preset_used(preset_) &&
      preset_message_ != PRESET_MESSAGE_CONFIRM) {
    // It will be overwritten.
    preset_message_ = PRESET_MESSAGE_CONFIRM;
  } else {
    settings_storage.RequestSavePreset(preset_);
    preset_message_ = PRESET_MESSAGE_SAVED;
  }
}

static const prog_char preset_messages[] PROGMEM =
    "click\0loaded\0" "empty\0sure?\0saved\0";
static const prog_uint8_t preset_message_offsets[] PROGMEM = {
  0, 6, 13, 19, 25
};

/* static */
void Ui::PrintPresets(uint8_t line, char* buffer, uint8_t width) {
  if (line == PRESETS_LINE_SLOT) {
    sprintf_P(buffer, settings_storage.preset_used(preset_) ?
        PSTR("slot%d  used") : PSTR("slot%d empty"), preset_ + 1);
    AlignRight(buffer + 4, width - 4);
    if (editing_) {
      buffer[5] = '>';
    }
    return;
  }
  strcpy_P(buffer, line == PRESETS_LINE_LOAD ? PSTR("load") : PSTR("save"));
  uint8_t message = line == active_control_ ?
      preset_message_ : static_cast<uint8_t>(PRESET_MESSAGE_NONE);
  strcpy_P(buffer + 4, preset_messages +
      pgm_read_byte(preset_message_offsets + message));
  AlignRight(buffer + 4, width - 4);
}

/* static */
bool Ui::IsCalibrationGuideLine(uint8_t control_id) {
  return sub_page_ == UI_SUB_PAGE_CALIBRATE && control_id == 0;
}

/* static */
void Ui::StartCalibrationGuide() {
  guide_step_ = 1;
}

/* static */
void Ui::NextCalibrationPoint() {
  // Saves the trim of this point before moving to the next one.
  signal_generator.SyncCalibration();
  signal_generator.SaveCalibration();
  uint8_t* point = &signal_generator.mutable_data()->cv_calibration.point;
  if (++*point >= kCvCalibrationNumPoints) {
    *point = 0;
  }
  signal_generator.SyncCalibration();
  if (++guide_step_ > kCvCalibrationNumPoints) {
    // All the points have been seen, and this is the first one again.
    StopCalibrationGuide();
  }
}

/* static */
void Ui::StopCalibrationGuide() {
  if (guide_step_) {
    guide_step_ = 0;
    // Remembers the point, to resume from it.
    settings_storage.RequestSave();
  }
}

/* static */
void Ui::RedrawCalibrationGuide() {
  char line_buffer[kLcdWidth + 1];
  const CvCalibrationSettings& calibration =
      signal_generator.data().cv_calibration;
  sprintf_P(line_buffer, PSTR("cal %2d/%d "),
      guide_step_, kCvCalibrationNumPoints);
  Parameter::PrintVoltage(
      (static_cast<int16_t>(calibration.point) - kCvCalibrationZeroPoint) *
          (CV_CALIBRATION_STEP_MV / 10),
      line_buffer + strlen(line_buffer));
  display.Print(0, line_buffer);
  int16_t trim = signal_generator.calibration_trim();
  if (trim) {
    strcpy_P(line_buffer, PSTR(" trim>"));
    Parameter::PrintTrim(trim, line_buffer + strlen(line_buffer));
  } else {
    strcpy_P(line_buffer, PSTR(" trim>0   unset?"));
  }
  uint8_t length = strlen(line_buffer);
  memset(line_buffer + length, ' ', kLcdWidth - length);
  line_buffer[kLcdWidth] = '\0';
  display.Print(1, line_buffer);
}

/* static */
void Ui::OnClick() {
  if (guide_step_) {
    NextCalibrationPoint();
    return;
  }
  if (IsCalibrationGuideLine(active_control_)) {
    StartCalibrationGuide();
    return;
  }
  if (page_ == UI_PAGE_CLOCK_OUT &&
      page_info_.first_parameter + active_control_ == PRM_RESET_SETTINGS) {
    if (!signal_generator.data().reset_confirm) {
      signal_generator.mutable_data()->reset_confirm = 1;
    } else {
      signal_generator.ResetSettings();
      frequency_counter.Init();
      pulse_counter.Init();
      settings_storage.RequestSave();
    }
    return;
  }
  if (page_ == UI_PAGE_GATE_OUT &&
      page_info_.first_parameter + active_control_ == PRM_GATE_FIRE) {
    signal_generator.FireBurst();
    return;
  }
  switch (sub_page_) {
    case UI_SUB_PAGE_PRESETS:
      if (active_control_ != PRESETS_LINE_SLOT) {
        OnPresetsClick();
        return;
      }
      // Not a setting: nothing to save.
      editing_ = !editing_;
      previous_value_ = preset_;
      return;

    case UI_SUB_PAGE_FREQUENCY:
      if (active_control_ != 0) {
        return;
      }
      break;

    case UI_SUB_PAGE_TUNER:
      vco_tuner.OnClick(VCO_TUNER_LINE_TUNE + active_control_);
      return;

    case UI_SUB_PAGE_DRIFT:
      vco_tuner.OnClick(VCO_TUNER_LINE_DRIFT + active_control_);
      return;

    case UI_SUB_PAGE_CLOCK_IN:
      pulse_counter.RestartAnalysis();
      ShowMessage(PSTR("RESTARTED"));
      return;

    case UI_SUB_PAGE_DELAY:
      pulse_counter.RestartLatencyStatistics();
      ShowMessage(PSTR("RESTARTED"));
      return;

    case UI_SUB_PAGE_CABLE_TEST:
      cable_tester.OnClick(active_control_);
      return;

    case UI_SUB_PAGE_POINTS:
    case UI_SUB_PAGE_MIDI_IN:
      // Read-only.
      return;
  }
  editing_ = !editing_;
  if (editing_) {
    previous_value_ = parameter_manager.GetValue(parameter_manager.parameter(
        page_info_.first_parameter + active_control_));
    // The trim is not in the parameter value, but in the calibration table.
    previous_trim_ = signal_generator.calibration_trim();
  } else {
    settings_storage.RequestSave();
  }
}

/* static */
void Ui::CancelEditing() {
  if (sub_page_ == UI_SUB_PAGE_PRESETS) {
    preset_ = previous_value_;
  } else {
    uint8_t index = page_info_.first_parameter + active_control_;
    parameter_manager.SetValue(
        parameter_manager.parameter(index), previous_value_);
    if (index == PRM_CV_CAL_TRIM) {
      signal_generator.set_calibration_trim(previous_trim_);
    } else if (index == PRM_MIDI_CHANNEL) {
      signal_generator.AllNotesOff();
    }
  }
  editing_ = false;
  ShowMessage(PSTR("CANCELLED"));
}

// Shorter ranges are quick enough to go through.
static const uint8_t kMinAcceleratedRange = 41;
// Between two steps of the encoder, in ms.
static const uint8_t kFastInterval = 50;
static const uint8_t kVeryFastInterval = 25;

/* static */
int8_t Ui::Accelerate(int8_t increment, const Parameter& parameter) {
  static uint32_t previous_time = 0;
  static uint16_t previous_interval = 0xffff;
  static int8_t previous_increment = 0;

  uint32_t now = milliseconds();
  uint32_t elapsed = now - previous_time;
  uint16_t interval = elapsed > 1000 ? 1000 : elapsed;
  if (increment != previous_increment) {
    // Never when the direction changes.
    interval = 1000;
  }
  // Two short intervals are needed.
  uint16_t slowest = interval > previous_interval ?
      interval : previous_interval;
  previous_time = now;
  previous_interval = interval;
  previous_increment = increment;
  if (static_cast<uint8_t>(parameter.max_value - parameter.min_value) <
      kMinAcceleratedRange) {
    return increment;
  }
  if (slowest < kVeryFastInterval) {
    return increment * 8;
  }
  return slowest < kFastInterval ? increment * 3 : increment;
}

/* static */
void Ui::OnIncrement(int8_t increment) {
  CancelReset();
  if (guide_step_) {
    signal_generator.IncrementCalibrationTrim(
        Accelerate(increment, parameter_manager.parameter(PRM_CV_CAL_TRIM)));
    return;
  }
  if (editing_ && sub_page_ == UI_SUB_PAGE_PRESETS) {
    int8_t preset = preset_ + increment;
    if (preset >= 0 && preset < kNumPresets) {
      preset_ = preset;
    }
    return;
  }
  if (!editing_) {
    // Scroll to the next control.
    active_control_ += increment;
    if (active_control_ < 0) {
      active_control_ = 0;
    } else if (active_control_ >= page_info_.num_lines) {
      active_control_ = page_info_.num_lines - 1;
    }
    // Scroll the screen if necessary.
    if (active_control_ >= scrolling_ + kLcdHeight) {
      scrolling_ = active_control_ - kLcdHeight + 1;
    } else if (active_control_ < scrolling_) {
      scrolling_ = active_control_;
    }
  } else {
    const Parameter& p = parameter_manager.parameter(
        page_info_.first_parameter + active_control_);
    uint8_t index = page_info_.first_parameter + active_control_;
    if (index == PRM_CV_CAL_TRIM) {
      // In 1/8 codes (0.375mV); faster turns move by 3/8 or 1 code.
      signal_generator.IncrementCalibrationTrim(Accelerate(increment, p));
    } else {
      parameter_manager.Increment(p, Accelerate(increment, p));
    }
    if (page_info_.first_parameter + active_control_ == PRM_MIDI_CHANNEL) {
      // The note offs of the previous channel would be ignored.
      signal_generator.AllNotesOff();
    }
  }
}

/* static */
void Ui::RedrawTitle() {
  // Title, and number of the sub-page, for example "TUNER        2/4".
  char line_buffer[kLcdWidth + 1];
  if (message_) {
    strcpy_P(line_buffer, message_);
    display.Print(0, line_buffer);
    return;
  }
  uint8_t first = FirstSubPage(page_);
  uint8_t count = 0;
  while (first + count < UI_SUB_PAGE_LAST &&
      SubPageToPage(first + count) == page_) {
    ++count;
  }
  strcpy(line_buffer, page_info_.title);
  AlignLeft(line_buffer, kLcdWidth - 3);
  sprintf_P(line_buffer + kLcdWidth - 3, PSTR("%d/%d"),
      sub_page_ - first + 1, count);
  display.Print(0, line_buffer);
}

/* static */
void Ui::RedrawBootScreen() {
  char line_buffer[kLcdWidth + 1];
  strcpy_P(line_buffer, PSTR("Forestcaver 2026"));
  display.Print(0, line_buffer);
  // Version on the left, cut if it is too long, and chip on the right.
  sprintf_P(line_buffer, PSTR("%-12.11s%4s"), FIRMWARE_VERSION, CHIP_NAME);
  display.Print(1, line_buffer);
}

/* static */
uint32_t Ui::ScreensaverDelayMs() {
  // Always valid: settings out of range are not loaded.
  uint8_t delay = signal_generator.data().gate.screensaver >>
      kScreensaverDelayShift;
  return pgm_read_byte(&screensaver_delay_minutes[delay]) * 60000UL;
}

/* static */
void Ui::RedrawScreensaver() {
  static const uint8_t kTextSize = 11;
  static const uint8_t kNumColumns = kLcdWidth - kTextSize + 1;
  uint8_t mode = signal_generator.data().gate.screensaver &
      kScreensaverModeMask;
  uint32_t elapsed = milliseconds() - input_time_ - ScreensaverDelayMs();
  char lines[kLcdHeight][kLcdWidth + 1];
  memset(lines, ' ', sizeof(lines));
  lines[0][kLcdWidth] = lines[1][kLcdWidth] = '\0';
  if (mode == SCREENSAVER_TEXT) {
    // Goes right on one line, then left on the other one.
    uint16_t step = elapsed / kScreensaverTextStepMs;
    uint8_t phase = step % (2 * (kNumColumns - 1));
    uint8_t column = phase < kNumColumns - 1 ? phase :
        2 * (kNumColumns - 1) - phase;
    uint8_t row = (step / (kNumColumns - 1)) & 1;
    memcpy_P(&lines[row][column], PSTR("Forestcaver"), kTextSize);
  } else if (mode == SCREENSAVER_ANIMATION) {
    // A sine wave which moves to the left, over both lines.
    uint8_t phase = elapsed / kScreensaverAnimationStepMs;
    for (uint8_t i = 0; i < kLcdWidth; ++i) {
      uint8_t height = pgm_read_byte(
          &screensaver_wave[(i + phase) & (kLcdWidth - 1)]);
      uint8_t row = height < 3 ? 1 : 0;
      lines[row][i] = pgm_read_byte(
          &screensaver_wave_characters[height < 3 ? height : height - 3]);
    }
  }
  // SCREENSAVER_BLANK: nothing.
  display.Print(0, lines[0]);
  display.Print(1, lines[1]);
}

/* static */
void Ui::RedrawScreen() {
  if (screensaver_visible_) {
    RedrawScreensaver();
    return;
  }
  if (boot_screen_visible_) {
    RedrawBootScreen();
    return;
  }
  if (title_visible_) {
    RedrawTitle();
    return;
  }
  if (guide_step_) {
    RedrawCalibrationGuide();
    return;
  }
  for (uint8_t i = 0; i < kLcdHeight; ++i) {
    if (i) {
      // Formatting a line takes some time: keep the output buffers full.
      signal_generator.Render();
    }
    RedrawLine(i);
  }
}

/* static */
void Ui::RedrawLine(uint8_t line) {
  char line_buffer[kLcdWidth + 1];
  uint8_t control_id = line + scrolling_;
  memset(line_buffer, ' ', sizeof(line_buffer));
  line_buffer[kLcdWidth] = '\0';
  PrintLine(control_id, line_buffer);
  PrintCursor(control_id, line_buffer);
  // Erases the end of the previous line.
  AlignLeft(line_buffer, kLcdWidth);
  display.Print(line, line_buffer);
}

/* static */
void Ui::PrintLine(uint8_t control_id, char* line_buffer) {
  char* buffer = line_buffer + 1;
  uint8_t width = kLcdWidth - 1;
  switch (sub_page_) {
    case UI_SUB_PAGE_FREQUENCY:
      if (control_id == 0) {
        frequency_counter.Print(buffer, width);
      } else {
        frequency_counter.PrintAlternate(buffer, width);
      }
      break;

    case UI_SUB_PAGE_PRESETS:
      PrintPresets(control_id, buffer, width);
      break;

    case UI_SUB_PAGE_TUNER:
      vco_tuner.Print(VCO_TUNER_LINE_TUNE + control_id, buffer, width);
      break;

    case UI_SUB_PAGE_POINTS:
      vco_tuner.Print(VCO_TUNER_LINE_POINTS + control_id, buffer, width);
      break;

    case UI_SUB_PAGE_DRIFT:
      vco_tuner.Print(VCO_TUNER_LINE_DRIFT + control_id, buffer, width);
      break;

    case UI_SUB_PAGE_PULSE:
      if (control_id == 0) {
        pulse_counter.PrintPeriod(buffer, width);
      } else {
        pulse_counter.PrintDuration(buffer, width);
      }
      break;

    case UI_SUB_PAGE_CLOCK_IN:
      pulse_counter.PrintAnalysis(control_id, buffer, width);
      break;

    case UI_SUB_PAGE_DELAY:
      pulse_counter.PrintLatency(control_id, buffer, width);
      break;

    case UI_SUB_PAGE_CABLE_TEST:
      cable_tester.Print(control_id, buffer, width);
      break;

    case UI_SUB_PAGE_MIDI_IN:
      midi_monitor.Print(control_id, buffer, width);
      break;

    default:
      if (IsCalibrationGuideLine(control_id)) {
        // Number of points left.
        uint8_t n = signal_generator.NumUntrimmedPoints();
        if (n) {
          sprintf_P(buffer, PSTR("guide %d unset"), n);
        } else {
          strcpy_P(buffer, PSTR("guide all set"));
        }
        AlignRight(buffer + 5, width - 5);
      } else {
        uint8_t index = page_info_.first_parameter + control_id;
        const Parameter& p = parameter_manager.parameter(index);
        bool edited = editing_ && control_id == active_control_;
        if (edited || parameter_manager.IsUsed(index)) {
          p.Format(
              parameter_manager.GetValue(p), edited ? '>' : ' ', buffer, width);
        } else {
          p.FormatUnused(buffer, width);
        }
      }
      break;
  }
}

/* static */
LineType Ui::GetLineType(uint8_t control_id) {
  switch (sub_page_) {
    case UI_SUB_PAGE_SETUP:
      return page_info_.first_parameter + control_id == PRM_RESET_SETTINGS ?
          LINE_TYPE_ACTION : LINE_TYPE_EDIT;

    case UI_SUB_PAGE_PRESETS:
      return control_id == PRESETS_LINE_SLOT ?
          LINE_TYPE_EDIT : LINE_TYPE_ACTION;

    case UI_SUB_PAGE_BURST:
      return page_info_.first_parameter + control_id == PRM_GATE_FIRE ?
          LINE_TYPE_ACTION : LINE_TYPE_EDIT;

    case UI_SUB_PAGE_CALIBRATE:
      return IsCalibrationGuideLine(control_id) ?
          LINE_TYPE_ACTION : LINE_TYPE_EDIT;

    case UI_SUB_PAGE_FREQUENCY:
      return control_id == 0 ? LINE_TYPE_EDIT : LINE_TYPE_READ_ONLY;

    case UI_SUB_PAGE_TUNER:
    case UI_SUB_PAGE_DRIFT:
    case UI_SUB_PAGE_CABLE_TEST:
      return control_id == 0 ? LINE_TYPE_ACTION : LINE_TYPE_READ_ONLY;

    case UI_SUB_PAGE_CLOCK_IN:
    case UI_SUB_PAGE_DELAY:
      return LINE_TYPE_ACTION;

    case UI_SUB_PAGE_POINTS:
    case UI_SUB_PAGE_MIDI_IN:
      return LINE_TYPE_READ_ONLY;

    default:
      return LINE_TYPE_EDIT;
  }
}

/* static */
void Ui::PrintCursor(uint8_t control_id, char* line_buffer) {
  if (control_id != active_control_) {
    bool above = scrolling_ > 0;
    bool below = scrolling_ + kLcdHeight < page_info_.num_lines;
    if (above && below) {
      line_buffer[0] = kScrollUpDown;
    } else if (above) {
      line_buffer[0] = kScrollUp;
    } else if (below) {
      line_buffer[0] = kScrollDown;
    }
    return;
  }
  if (!editing_) {
    LineType type = GetLineType(control_id);
    line_buffer[0] = type == LINE_TYPE_EDIT ? '>' :
        (type == LINE_TYPE_ACTION ? kActionCursor : kReadOnlyCursor);
  } else if (page_ >= UI_PAGE_AUDIO_IN) {
    // Between the name and the value, if there is room. The parameters of the
    // output pages are already marked.
    line_buffer[line_buffer[5] == ' ' ? 5 : 0] = '>';
  }
}

/* static */
void Ui::EndEditing() {
  if (editing_) {
    editing_ = false;
    settings_storage.RequestSave();
  }
  StopCalibrationGuide();
}

/* static */
void Ui::OnPageButton(UiPage page) {
  CancelReset();
  if (page != page_) {
    ChangeSubPage(page_sub_page_[page]);
  } else if (editing_) {
    CancelEditing();
  } else if (guide_step_) {
    EndEditing();
  } else {
    // Next sub-page.
    uint8_t next = sub_page_ + 1;
    if (next == UI_SUB_PAGE_LAST || SubPageToPage(next) != page) {
      next = FirstSubPage(page);
    }
    ChangeSubPage(next);
  }
}

/* static */
void Ui::ChangeSubPage(uint8_t sub_page) {
  EndEditing();
  sub_page_active_control_[sub_page_] = active_control_;
  sub_page_scrolling_[sub_page_] = scrolling_;

  // Stop everything which can't be seen on the new sub-page.
  VcoTunerMode mode = vco_tuner.mode();
  if (!(mode == VCO_TUNER_TUNE &&
          (sub_page == UI_SUB_PAGE_TUNER || sub_page == UI_SUB_PAGE_POINTS)) &&
      !(mode == VCO_TUNER_DRIFT && sub_page == UI_SUB_PAGE_DRIFT)) {
    vco_tuner.Stop();
  }
  if (sub_page != UI_SUB_PAGE_CABLE_TEST) {
    cable_tester.Stop();
  }
  UiPage page = static_cast<UiPage>(SubPageToPage(sub_page));
  if (page != page_) {
    pulse_counter.RestartAnalysis();
    pulse_counter.RestartLatencyStatistics();
  }

  page_ = page;
  sub_page_ = sub_page;
  page_sub_page_[page] = sub_page;
  memcpy_P(&page_info_, &sub_pages[sub_page], sizeof(SubPageInfo));
  active_control_ = sub_page_active_control_[sub_page];
  scrolling_ = sub_page_scrolling_[sub_page];
  sub_page_time_ = milliseconds();
  ShowMessage(NULL);
}

/* static */
void Ui::ShowMessage(const prog_char* message) {
  // NULL shows the title.
  message_ = message;
  boot_screen_visible_ = false;
  title_visible_ = true;
  title_time_ = milliseconds();
}

/* static */
void Ui::UpdateCalibrationMode() {
  // While the calibration point or its trim is being edited, the CV output
  // is held at the calibrated voltage of the selected point. Leaving edit
  // mode stores the calibration table.
  signal_generator.SyncCalibration();
  bool mode = guide_step_ != 0;
  if (editing_ && page_ == UI_PAGE_CV_OUT) {
    uint8_t parameter = page_info_.first_parameter + active_control_;
    mode = parameter == PRM_CV_CAL_POINT || parameter == PRM_CV_CAL_TRIM;
  }
  bool previous_mode = signal_generator.cv_calibration_mode();
  if (mode != previous_mode) {
    signal_generator.set_cv_calibration_mode(mode);
    if (previous_mode) {
      signal_generator.SaveCalibration();
    }
  }
}

/* static */
void Ui::Poll() {
  ++cycle_;
  // I
  int8_t increment = encoder_.Read();
  if (increment != 0) {
    queue_.AddEvent(CONTROL_ENCODER, 0, increment);
  }
  if (encoder_.clicked()) {
    queue_.AddEvent(CONTROL_ENCODER_CLICK, 0, 1);
  }
  
  if ((cycle_ & 0x3) == 0) {
    switches_.Read();
    for (uint8_t i = 0; i < 6; ++i) {
      // As soon as it is pressed.
      if (switches_.lowered(i)) {
        queue_.AddEvent(CONTROL_SWITCH, 5 - i, 1);
      }
    }
    uint8_t leds_byte = 1 << page_;
    if (gate_) {
      leds_byte |= 1 << UI_PAGE_GATE_IN;
      gate_ = false;
    }
    leds_.Write(leds_byte);
  }
  lcd.Tick();
}

/* static */
void Ui::DoEvents() {
  display.Tick();
  
  bool redraw = false;
  while (queue_.available()) {
    Event e = queue_.PullEvent();
    queue_.Touch();
    redraw = true;
    input_time_ = milliseconds();

    if (screensaver_visible_) {
      // The first event only ends the screensaver: the screen did not show what
      // it would change.
      screensaver_visible_ = false;
      continue;
    }

    if (boot_screen_visible_ && e.control_type != CONTROL_SWITCH) {
      // The encoder only skips the boot screen: the line it would change is not
      // visible yet.
      ShowMessage(NULL);
      continue;
    }
    
    switch (e.control_type) {
      case CONTROL_ENCODER_CLICK:
        title_visible_ = false;
        OnClick();
        break;
        
      case CONTROL_ENCODER:
        title_visible_ = false;
        OnIncrement(e.value);
        break;
        
      case CONTROL_SWITCH:
        OnPageButton(static_cast<UiPage>(e.control_id));
        break;
    }
  }
  UpdateCalibrationMode();

  if (milliseconds() - sub_page_time_ > kSavePageDelayMs) {
    settings_storage.RequestSavePage(sub_page_);
  }

  if (boot_screen_visible_) {
    if (milliseconds() - title_time_ > kBootScreenDurationMs) {
      // Then the title of the page.
      ShowMessage(NULL);
      redraw = true;
    }
  } else if (title_visible_ &&
      milliseconds() - title_time_ > kTitleDurationMs) {
    title_visible_ = false;
    redraw = true;
  }

  uint8_t screensaver = signal_generator.data().gate.screensaver &
      kScreensaverModeMask;
  if (!screensaver_visible_ && screensaver != SCREENSAVER_OFF &&
      page_ < UI_PAGE_AUDIO_IN && !editing_ && !guide_step_ &&
      !boot_screen_visible_ &&
      milliseconds() - input_time_ > ScreensaverDelayMs()) {
    // Not on the measurement pages: their readings change without any event.
    screensaver_visible_ = true;
    title_visible_ = false;
    redraw = true;
  }

  // The screensaver is drawn often enough to move at each of its steps.
  if (queue_.idle_time_ms() > 1000 || (screensaver_visible_ &&
      queue_.idle_time_ms() > kScreensaverRedrawMs)) {
    queue_.Touch();
    redraw = true;
  }

  static uint8_t pending_lines = 0;
  static uint32_t pending_time = 0;
  static uint8_t line = 0;
  uint8_t new_lines = 0;
  if (redraw) {
    new_lines = (1 << kLcdHeight) - 1;
  } else if (page_ >= UI_PAGE_AUDIO_IN && !title_visible_ &&
      queue_.idle_time_ms() > 50) {
    // Redraw measurement page at 10 Hz, one line at a time.
    queue_.Touch();
    new_lines = 1 << (line ^ 1);
  }
  if (new_lines && !pending_lines) {
    pending_time = milliseconds();
  }
  pending_lines |= new_lines;

  // When there is not enough CPU time, the screen waits until the output buffers
  // are full before each line: a slower screen is better than gaps.
  if (pending_lines && (signal_generator.buffers_full() ||
      milliseconds() - pending_time > kMaxDrawDelayMs)) {
    if (title_visible_ || guide_step_ || screensaver_visible_) {
      display.Clear();
      RedrawScreen();
      pending_lines = 0;
    } else {
      // The other line first, so that both are drawn when there are many events.
      line ^= 1;
      if (!(pending_lines & (1 << line))) {
        line ^= 1;
      }
      RedrawLine(line);
      pending_lines &= ~(1 << line);
      pending_time = milliseconds();
    }
  }
}

}  // namespace ambika
