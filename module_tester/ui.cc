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

namespace module_tester {

// Lines of the gate input page.
static const uint8_t kLatencyFirstLine = 3;
static const uint8_t kClockAnalysisFirstLine =
    kLatencyFirstLine + LATENCY_NUM_LINES;
static const uint8_t kCableTesterFirstLine =
    kClockAnalysisFirstLine + CLOCK_ANALYSIS_NUM_LINES;
static const uint8_t kMidiMonitorFirstLine =
    kCableTesterFirstLine + CABLE_TESTER_NUM_LINES;

const prog_PageInfo page_registry[] PROGMEM = {
  // Clock output
  {
    8,
    PRM_CLOCK_TEMPO
  },
  // Gate output
  {
    9,
    PRM_GATE_PERIOD
  },
  // CV output
  // The last line is the calibration guide, which is not a parameter.
  {
    13,
    PRM_CV_MODE
  },
  // Audio output
  {
    8,
    PRM_SYNTH_MODE
  },
  // Audio input
  {
    1 + VCO_TUNER_NUM_LINES,
    PRM_FREQUENCY_COUNTER_UNIT
  },
  // Gate input
  {
    kMidiMonitorFirstLine + MIDI_MONITOR_NUM_LINES,
    PRM_PULSE_COUNTER_UNIT
  }
};

/* <static> */
uint8_t Ui::cycle_;
bool Ui::editing_;
uint8_t Ui::guide_step_;
int8_t Ui::page_active_control_[kNumPages];
int8_t Ui::page_scrolling_[kNumPages];
bool Ui::gate_;
UiPage Ui::page_;
PageInfo Ui::page_info_;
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
  page_ = UI_PAGE_GATE_IN;  // Any other page.
  ChangePage(UI_PAGE_CLOCK_OUT);
  display.Clear();
  lcd.SetCustomCharMapRes(&chr_special_characters[0], 7, 1);
  RedrawScreen();
}

/* static */
void Ui::CancelReset() {
  signal_generator.mutable_data()->reset_confirm = 0;
}

/* static */
bool Ui::OnCalibrationGuideLine() {
  return page_ == UI_PAGE_CV_OUT &&
      active_control_ == page_info_.num_parameters - 1;
}

/* static */
void Ui::StartCalibrationGuide() {
  guide_step_ = 1;
}

/* static */
void Ui::NextCalibrationPoint() {
  // Copies the trim to the table before it is replaced.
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
  int16_t trim = static_cast<int16_t>(calibration.trim) - 128;
  if (trim) {
    sprintf_P(line_buffer, PSTR(" trim>%+d"), trim);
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
  if (OnCalibrationGuideLine()) {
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
  if (page_ == UI_PAGE_AUDIO_IN && active_control_ > 0) {
    // Start/stop the VCO tuning helper; the other lines are read-only.
    vco_tuner.OnClick(active_control_ - 1);
    return;
  }
  if (page_ == UI_PAGE_GATE_IN && active_control_ > 1) {
    // Restart the analysis, or start/stop the test; the other lines are read-only.
    if (active_control_ == kCableTesterFirstLine + CABLE_TESTER_LINE_TEST) {
      cable_tester.OnClick(CABLE_TESTER_LINE_TEST);
    } else if (active_control_ >= kClockAnalysisFirstLine &&
        active_control_ < kCableTesterFirstLine) {
      pulse_counter.RestartAnalysis();
    } else if (active_control_ >= kLatencyFirstLine - 1 &&
        active_control_ < kClockAnalysisFirstLine) {
      pulse_counter.RestartLatencyStatistics();
    }
    return;
  }
  editing_ = !editing_;
  if (!editing_) {
    settings_storage.RequestSave();
  }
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
    parameter_manager.Increment(
        parameter_manager.parameter(PRM_CV_CAL_TRIM), increment);
    return;
  }
  if (!editing_) {
    // Scroll to the next control.
    active_control_ += increment;
    if (active_control_ < 0) {
      active_control_ = 0;
    } else if (active_control_ >= page_info_.num_parameters) {
      active_control_ = page_info_.num_parameters - 1;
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
    // The calibration needs precision.
    parameter_manager.Increment(
        p, index == PRM_CV_CAL_TRIM ? increment : Accelerate(increment, p));
    if (page_info_.first_parameter + active_control_ == PRM_MIDI_CHANNEL) {
      // The note offs of the previous channel would be ignored.
      signal_generator.AllNotesOff();
    }
  }
}

/* static */
void Ui::RedrawScreen() {
  if (guide_step_) {
    RedrawCalibrationGuide();
    return;
  }
  if (page_ < UI_PAGE_AUDIO_IN) {
    RedrawScreenOutput();
  } else if (page_ == UI_PAGE_AUDIO_IN) {
    RedrawScreenAudioIn();
  } else if (page_ == UI_PAGE_GATE_IN) {
    RedrawScreenGateIn();
  }
}

/* static */
void Ui::RedrawScreenOutput() {
  char line_buffer[kLcdWidth + 1];

  for (uint8_t i = 0; i < kLcdHeight; ++i) {
    uint8_t control_id = i + scrolling_;
    
    memset(line_buffer, ' ', sizeof(line_buffer));
    line_buffer[kLcdWidth] = '\0';
    if (control_id == active_control_ && !editing_) {
      line_buffer[0] = '>';
    }
    if (page_ == UI_PAGE_CV_OUT &&
        control_id == page_info_.num_parameters - 1) {
      // Number of points left.
      uint8_t n = signal_generator.NumUntrimmedPoints();
      if (n) {
        sprintf_P(line_buffer + 1, PSTR("guide %d unset"), n);
      } else {
        strcpy_P(line_buffer + 1, PSTR("guide all set"));
      }
      AlignRight(line_buffer + 6, kLcdWidth - 6);
    } else if (page_ <= UI_PAGE_AUDIO_OUT) {
      const Parameter& p = parameter_manager.parameter(
          page_info_.first_parameter + control_id);
      p.Format(
          parameter_manager.GetValue(p),
          editing_ && control_id == active_control_ ? '>' : ' ',
          line_buffer + 1,
          kLcdWidth - 1);
    }
    display.Print(i, line_buffer);
  }
}

/* static */
void Ui::PrintCursor(uint8_t control_id, char* line_buffer) {
  if (control_id == active_control_) {
    // Between the name and the value when editing, if there is room.
    line_buffer[editing_ && line_buffer[5] == ' ' ? 5 : 0] = '>';
  }
}

/* static */
void Ui::RedrawScreenAudioIn() {
  char line_buffer[kLcdWidth + 1];
  for (uint8_t i = 0; i < kLcdHeight; ++i) {
    uint8_t control_id = i + scrolling_;
    memset(line_buffer, ' ', sizeof(line_buffer));
    line_buffer[kLcdWidth] = '\0';
    if (control_id == 0) {
      frequency_counter.Print(line_buffer + 1, kLcdWidth - 1);
    } else {
      vco_tuner.Print(control_id - 1, line_buffer + 1, kLcdWidth - 1);
    }
    PrintCursor(control_id, line_buffer);
    display.Print(i, line_buffer);
  }
}

/* static */
void Ui::RedrawScreenGateIn() {
  char line_buffer[kLcdWidth + 1];
  for (uint8_t i = 0; i < kLcdHeight; ++i) {
    uint8_t control_id = i + scrolling_;
    memset(line_buffer, ' ', sizeof(line_buffer));
    line_buffer[kLcdWidth] = '\0';
    if (control_id == 0) {
      pulse_counter.PrintPeriod(line_buffer + 1, kLcdWidth - 1);
    } else if (control_id == 1) {
      pulse_counter.PrintDuration(line_buffer + 1, kLcdWidth - 1);
    } else if (control_id == 2) {
      pulse_counter.PrintLatency(line_buffer + 1, kLcdWidth - 1);
    } else if (control_id < kClockAnalysisFirstLine) {
      pulse_counter.PrintLatencyStatistics(
          control_id - kLatencyFirstLine, line_buffer + 1, kLcdWidth - 1);
    } else if (control_id < kCableTesterFirstLine) {
      pulse_counter.PrintAnalysis(
          control_id - kClockAnalysisFirstLine, line_buffer + 1, kLcdWidth - 1);
    } else if (control_id < kMidiMonitorFirstLine) {
      cable_tester.Print(
          control_id - kCableTesterFirstLine, line_buffer + 1, kLcdWidth - 1);
    } else {
      midi_monitor.Print(
          control_id - kMidiMonitorFirstLine, line_buffer + 1, kLcdWidth - 1);
    }
    PrintCursor(control_id, line_buffer);
    display.Print(i, line_buffer);
  }
}

/* static */
void Ui::ChangePage(UiPage page) {
  CancelReset();
  if (page == page_) {
    // The button of the current page only ends what is being edited.
    if (editing_) {
      editing_ = false;
      settings_storage.RequestSave();
    }
    StopCalibrationGuide();
    return;
  }
  page_active_control_[page_] = active_control_;
  page_scrolling_[page_] = scrolling_;
  if (editing_) {
    settings_storage.RequestSave();
  }
  StopCalibrationGuide();
  vco_tuner.Stop();
  cable_tester.Stop();
  pulse_counter.RestartAnalysis();
  pulse_counter.RestartLatencyStatistics();
  page_ = page;
  memcpy_P(&page_info_, &page_registry[page], sizeof(PageInfo));
  scrolling_ = page_scrolling_[page];
  active_control_ = page_active_control_[page];
  editing_ = false;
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
    
    switch (e.control_type) {
      case CONTROL_ENCODER_CLICK:
        OnClick();
        break;
        
      case CONTROL_ENCODER:
        OnIncrement(e.value);
        break;
        
      case CONTROL_SWITCH:
        ChangePage(static_cast<UiPage>(e.control_id));
        break;
    }
    redraw = true;
  }
  UpdateCalibrationMode();
  
  if (queue_.idle_time_ms() > 1000) {
    queue_.Touch();
    redraw = true;
  }

  if (queue_.idle_time_ms() > 100 && page_ >= UI_PAGE_AUDIO_IN) {
    // Redraw measurement page at 10 Hz.
    queue_.Touch();
    redraw = true;
  }
  
  if (redraw) {
    display.Clear();
    RedrawScreen();
  }
}

}  // namespace ambika
