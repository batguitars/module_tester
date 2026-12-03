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
// MIDI monitor.

#include "module_tester/midi_monitor.h"

#include <stdio.h>
#include <string.h>

#include <avr/pgmspace.h>
#include <util/atomic.h>

#include "avrlib/string.h"
#include "avrlib/time.h"

#include "module_tester/parameter.h"

namespace module_tester {

using namespace avrlib;

// Two beats.
static const uint8_t kClocksPerMeasurement = 48;
static const uint16_t kClockTimeoutMs = 1000;

/* static */
MidiMonitorMessage MidiMonitor::messages_[kMidiMonitorSize];

/* static */
uint8_t MidiMonitor::num_clocks_;

/* static */
uint16_t MidiMonitor::clock_time_;

/* static */
uint16_t MidiMonitor::clock_start_time_;

/* static */
uint16_t MidiMonitor::clock_interval_;

/* static */
void MidiMonitor::OnMessage(uint8_t status, const uint8_t* data) {
  // Ignores active sensing (sent all the time), the clock (not a message for
  // the main loop), and all but the first byte of SysEx messages.
  if (status < 0x80 || status == 0xfe || status == 0xf8 || status == 0xf7 ||
      (status == 0xf0 && messages_[0].status == 0xf0)) {
    return;
  }
  memmove(&messages_[1], &messages_[0],
          sizeof(MidiMonitorMessage) * (kMidiMonitorSize - 1));
  messages_[0].status = status;
  messages_[0].data[0] = data[0];
  messages_[0].data[1] = data[1];
}

/* static */
void MidiMonitor::OnClock() {
  uint16_t now = milliseconds();
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    if (static_cast<uint16_t>(now - clock_time_) > kClockTimeoutMs) {
      // First clock after a pause.
      num_clocks_ = 0;
      clock_start_time_ = now;
      clock_interval_ = 0;
    } else if (++num_clocks_ == kClocksPerMeasurement) {
      clock_interval_ = now - clock_start_time_;
      clock_start_time_ = now;
      num_clocks_ = 0;
    }
    clock_time_ = now;
  }
}

static const prog_char realtime_names[] PROGMEM =
    "tick \0start\0cont.\0stop \0";

/* static */
void MidiMonitor::Print(uint8_t line, char* buffer, uint8_t width) {
  if (line == MIDI_MONITOR_LINE_CLOCK) {
    uint16_t interval;
    uint16_t age;
    uint16_t now = milliseconds();
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
      interval = clock_interval_;
      age = now - clock_time_;
      // Avoids showing an old tempo when the 16-bit time wraps around.
      if (age > kClockTimeoutMs && age < 0x8000) {
        clock_interval_ = interval = 0;
      }
    }
    if (interval) {
      sprintf_P(buffer, PSTR("midi%.1fbpm"), 120000.0f / interval);
    } else {
      strcpy_P(buffer, PSTR("midi----"));
    }
    AlignRight(buffer + 4, width - 4);
    return;
  }

  const MidiMonitorMessage& m = messages_[line - MIDI_MONITOR_LINE_MESSAGES];
  uint8_t channel = (m.status & 0x0f) + 1;
  char note[4];
  switch (m.status >> 4) {
    case 0x8:
    case 0x9:
      Parameter::PrintNote(m.data[0], note);
      if ((m.status & 0x10) && m.data[1]) {
        sprintf_P(buffer, PSTR("%2d on  %s %3d"), channel, note, m.data[1]);
      } else {
        sprintf_P(buffer, PSTR("%2d off %s"), channel, note);
      }
      break;
    case 0xa:
      Parameter::PrintNote(m.data[0], note);
      sprintf_P(buffer, PSTR("%2d pat %s %3d"), channel, note, m.data[1]);
      break;
    case 0xb:
      sprintf_P(buffer, PSTR("%2d cc  %3d %3d"), channel, m.data[0], m.data[1]);
      break;
    case 0xc:
      sprintf_P(buffer, PSTR("%2d prog %d"), channel, m.data[0] + 1);
      break;
    case 0xd:
      sprintf_P(buffer, PSTR("%2d aft %d"), channel, m.data[0]);
      break;
    case 0xe:
      sprintf_P(buffer, PSTR("%2d bend %+d"), channel,
          (m.data[1] << 7) + m.data[0] - 8192);
      break;
    case 0xf:
      if (m.status >= 0xf9 && m.status <= 0xfc) {
        strcpy_P(buffer, realtime_names + 6 * (m.status - 0xf9));
      } else {
        strcpy_P(buffer, m.status == 0xf0 ? PSTR("sysex") :
            (m.status == 0xff ? PSTR("reset") : PSTR("system")));
      }
      break;
    default:
      strcpy_P(buffer, PSTR("----"));
      break;
  }
  // Pads the line; it is followed by nothing.
  uint8_t length = strlen(buffer);
  memset(buffer + length, ' ', width - length);
  buffer[width] = '\0';
}

/* extern */
MidiMonitor midi_monitor;

}  // namespace module_tester
