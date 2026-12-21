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

#ifndef MODULE_TESTER_UI_H_
#define MODULE_TESTER_UI_H_

#include "avrlib/base.h"

#include "avrlib/devices/pot_scanner.h"
#include "avrlib/devices/switch.h"
#include "avrlib/ui/event_queue.h"

#include "module_tester/debounced_encoder.h"
#include "module_tester/hardware_config.h"
// #include "controller/resources.h"

namespace module_tester {

using namespace avrlib;

typedef DebouncedEncoder<EncoderALine, EncoderBLine, EncoderClickLine> Encoder;
typedef DebouncedSwitches<IOEnableLine, IOClockLine, IOInputLine, 6> Switches;
typedef ShiftRegisterOutput<IOEnableLine, IOClockLine, IOOutputLine, 8, MSB_FIRST> Leds;

enum UiPage {
  UI_PAGE_CLOCK_OUT,
  UI_PAGE_GATE_OUT,
  UI_PAGE_CV_OUT,
  UI_PAGE_AUDIO_OUT,
  UI_PAGE_AUDIO_IN,
  UI_PAGE_GATE_IN
};

static const uint8_t kNumPages = 6;

// Each press on the button of the current page selects its next sub-page.
enum UiSubPage {
  UI_SUB_PAGE_CLOCK,
  UI_SUB_PAGE_SETUP,
  UI_SUB_PAGE_PRESETS,

  UI_SUB_PAGE_GATE,
  UI_SUB_PAGE_PATTERN,
  UI_SUB_PAGE_BURST,

  UI_SUB_PAGE_CV,
  UI_SUB_PAGE_NOTES,
  UI_SUB_PAGE_CALIBRATE,

  UI_SUB_PAGE_AUDIO,
  UI_SUB_PAGE_ENVELOPE,

  UI_SUB_PAGE_FREQUENCY,
  UI_SUB_PAGE_TUNER,
  UI_SUB_PAGE_POINTS,
  UI_SUB_PAGE_DRIFT,

  UI_SUB_PAGE_PULSE,
  UI_SUB_PAGE_CLOCK_IN,
  UI_SUB_PAGE_DELAY,
  UI_SUB_PAGE_CABLE_TEST,
  UI_SUB_PAGE_MIDI_IN,

  UI_SUB_PAGE_LAST
};

// What a click on a line does.
enum LineType {
  LINE_TYPE_EDIT,
  LINE_TYPE_ACTION,
  LINE_TYPE_READ_ONLY
};

// Lines of the presets sub-page.
enum PresetsLine {
  PRESETS_LINE_SLOT,
  PRESETS_LINE_LOAD,
  PRESETS_LINE_SAVE,
  PRESETS_NUM_LINES
};

// Shown instead of "click" after a click on load or save.
enum PresetMessage {
  PRESET_MESSAGE_NONE,
  PRESET_MESSAGE_LOADED,
  PRESET_MESSAGE_EMPTY,
  PRESET_MESSAGE_CONFIRM,
  PRESET_MESSAGE_SAVED
};

static const uint8_t kTitleSize = 11;

struct SubPageInfo {
  uint8_t page;
  uint8_t num_lines;
  // Parameter of the first line, if any.
  uint8_t first_parameter;
  char title[kTitleSize + 1];
};

typedef SubPageInfo PROGMEM prog_SubPageInfo;

struct Parameter;

class Ui {
 public:
  Ui() { }
  
  static void Init();
  static void Poll();
  static void DoEvents();
  static void FlushEvents() {
    queue_.Flush();
  }
  static void OnClick();
  static void OnIncrement(int8_t increment);

  static void OnPageButton(UiPage page);
  static void RedrawScreen();
  
  static uint8_t has_events() {
    return queue_.available();
  }
  
  static void set_gate(bool gate) {
    if (!gate_) {
      gate_ = gate;
    }
  }
  
 private:
  static void ChangeSubPage(uint8_t sub_page);
  static void EndEditing();
  // Restores the value.
  static void CancelEditing();
  static void PrintLine(uint8_t control_id, char* line_buffer);
  static void RedrawTitle();
  static void OnPresetsClick();
  static void PrintPresets(uint8_t line, char* buffer, uint8_t width);
  static void RedrawLine(uint8_t line);
  static void UpdateCalibrationMode();
  // Calibration guide: goes through all the calibration points.
  static bool IsCalibrationGuideLine(uint8_t control_id);
  static void StartCalibrationGuide();
  static void NextCalibrationPoint();
  static void StopCalibrationGuide();
  static void RedrawCalibrationGuide();
  // Number of steps for an encoder event: more than 1 when it is turned fast.
  static int8_t Accelerate(int8_t increment, const Parameter& parameter);
  static LineType GetLineType(uint8_t control_id);
  // Marks the line as selected or edited, or shows that there are more lines.
  static void PrintCursor(uint8_t control_id, char* line_buffer);
  static void ShowMessage(const prog_char* message);
  static void RedrawBootScreen();
  static void RedrawScreensaver();
  static uint32_t ScreensaverDelayMs();
  static void CancelReset();
   
  static uint8_t cycle_;
  
  static bool editing_;
  // Number of the current point, or 0 when the guide is not used.
  static uint8_t guide_step_;
  static uint8_t sub_page_;
  static uint8_t preset_;
  static uint8_t preset_message_;
  // Value before it was edited.
  static uint8_t previous_value_;
  static int16_t previous_trim_;
  static uint32_t sub_page_time_;
  // Used to return to the same sub-page of each page, and to the same line.
  static uint8_t page_sub_page_[kNumPages];
  static int8_t sub_page_active_control_[UI_SUB_PAGE_LAST];
  static int8_t sub_page_scrolling_[UI_SUB_PAGE_LAST];
  // The title, or a message, is shown for a short time.
  static const prog_char* message_;
  static bool title_visible_;
  static uint32_t title_time_;
  // Name and version, at power-on. title_visible_ is also true.
  static bool boot_screen_visible_;
  // Shown after a long time without buttons or encoder, on the output pages.
  static bool screensaver_visible_;
  static uint32_t input_time_;
  static bool gate_;
  
  static int8_t scrolling_;
  static int8_t active_control_;
  static SubPageInfo page_info_;
  static UiPage page_;
  static Encoder encoder_;
  static Switches switches_;
  static Leds leds_;
  static EventQueue<8> queue_;

  DISALLOW_COPY_AND_ASSIGN(Ui);
};

extern Ui ui;

}  // namespace module_tester

#endif  // MODULE_TESTER_UI_H_
