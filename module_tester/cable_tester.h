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
// Cable and self test. All the outputs send a square wave or a sine of a known
// period, which is different for each output, so it is possible to tell which
// of them is connected to each input, and to detect interruptions.

#ifndef MODULE_TESTER_CABLE_TESTER_H_
#define MODULE_TESTER_CABLE_TESTER_H_

#include "avrlib/base.h"

namespace module_tester {

enum CableTesterLine {
  CABLE_TESTER_LINE_TEST,
  CABLE_TESTER_LINE_SIGNALS,
  CABLE_TESTER_LINE_GATE_FOUND,
  CABLE_TESTER_LINE_AUDIO_FOUND,
  CABLE_TESTER_NUM_LINES
};

enum TestSignal {
  TEST_SIGNAL_NONE,
  TEST_SIGNAL_CLOCK,
  TEST_SIGNAL_GATE,
  TEST_SIGNAL_CV,
  TEST_SIGNAL_AUDIO,
  TEST_SIGNAL_LAST
};

struct CableTesterInput {
  uint8_t signal;  // Identified signal.
  uint8_t candidate;
  uint8_t count;  // Number of consecutive periods of the candidate.
  uint8_t drops;
  uint8_t seen;  // Bit mask of all the signals identified so far.
  bool active;
  uint32_t last_active_time;
};

class CableTester {
 public:
  CableTester() { }

  static void OnClick(uint8_t line);
  static void Stop();
  static void Tick();
  static void Print(uint8_t line, char* buffer, uint8_t width);

  // Called by the interrupts, for each rising edge. The unit of the period is
  // 510 (DAC interrupt) or 512 CPU cycles.
  static inline void OnGateEdge(uint32_t period) {
    if (running_) {
      OnEdge(&gate_, period);
    }
  }
  static inline void OnAudioEdge(uint32_t cycles) {
    if (running_) {
      OnEdge(&audio_, cycles >> 9);
    }
  }

  // Also used by the assembly code of the audio input interrupt.
  static volatile bool running_;

 private:
  static void OnEdge(CableTesterInput* input, uint32_t period);
  static void CheckTimeout(CableTesterInput* input);
  static void PrintFound(const CableTesterInput& input, char* buffer);

  static CableTesterInput gate_;
  static CableTesterInput audio_;

  DISALLOW_COPY_AND_ASSIGN(CableTester);
};

extern CableTester cable_tester;

}  // namespace module_tester

#endif  // MODULE_TESTER_CABLE_TESTER_H_
