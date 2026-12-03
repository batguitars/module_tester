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
// MIDI monitor: shows the last messages received on any channel, and the tempo
// of the MIDI clock.

#ifndef MODULE_TESTER_MIDI_MONITOR_H_
#define MODULE_TESTER_MIDI_MONITOR_H_

#include "avrlib/base.h"

namespace module_tester {

static const uint8_t kMidiMonitorSize = 4;

enum MidiMonitorLine {
  MIDI_MONITOR_LINE_CLOCK,
  MIDI_MONITOR_LINE_MESSAGES,
  MIDI_MONITOR_NUM_LINES = MIDI_MONITOR_LINE_MESSAGES + kMidiMonitorSize
};

struct MidiMonitorMessage {
  uint8_t status;  // 0 when there is no message.
  uint8_t data[2];
};

class MidiMonitor {
 public:
  MidiMonitor() { }

  static void OnMessage(uint8_t status, const uint8_t* data);
  // Called by the timer interrupt for each MIDI clock.
  static void OnClock();

  static void Print(uint8_t line, char* buffer, uint8_t width);

 private:
  // Most recent first.
  static MidiMonitorMessage messages_[kMidiMonitorSize];

  static uint8_t num_clocks_;
  static uint16_t clock_time_;
  static uint16_t clock_start_time_;
  static uint16_t clock_interval_;  // 0 when it is not known.

  DISALLOW_COPY_AND_ASSIGN(MidiMonitor);
};

extern MidiMonitor midi_monitor;

}  // namespace module_tester

#endif  // MODULE_TESTER_MIDI_MONITOR_H_
