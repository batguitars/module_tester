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
// Storage of the settings in the internal EEPROM.

#ifndef MODULE_TESTER_SETTINGS_STORAGE_H_
#define MODULE_TESTER_SETTINGS_STORAGE_H_

#include "avrlib/base.h"

#include "module_tester/frequency_counter.h"
#include "module_tester/pulse_counter.h"
#include "module_tester/signal_generator.h"

namespace module_tester {

struct SettingsImage {
  uint8_t magic;
  SignalGeneratorSettings signal_generator;
  FrequencyCounterSettings frequency_counter;
  PulseCounterSettings pulse_counter;
  uint8_t checksum;
};

class SettingsStorage {
 public:
  SettingsStorage() { }

  // Restores the settings, if the EEPROM contains valid ones.
  static void Load();
  // Saves the settings in the background: Tick() writes at most one byte each
  // time, and never waits, since a write takes as long as the audio buffer.
  static void RequestSave();
  static void Tick();

 private:
  static uint8_t Checksum();

  static SettingsImage image_;
  static uint8_t write_index_;

  DISALLOW_COPY_AND_ASSIGN(SettingsStorage);
};

extern SettingsStorage settings_storage;

}  // namespace module_tester

#endif  // MODULE_TESTER_SETTINGS_STORAGE_H_
