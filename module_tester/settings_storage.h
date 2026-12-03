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

static const uint8_t kNumPresets = 4;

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

  // Presets: copies of all the settings, except the CV calibration. Saving and
  // loading are also done in the background, in this order.
  static void RequestSavePreset(uint8_t preset);
  static void RequestLoadPreset(uint8_t preset);
  // Last sub-page used, shown at power-on. LoadPage returns 0xff if there is
  // none. RequestSavePage does nothing if it has not changed.
  static uint8_t LoadPage();
  static inline void RequestSavePage(uint8_t page) {
    if (page != page_) {
      SavePage(page);
    }
  }
  static inline bool preset_used(uint8_t preset) {
    return used_presets_ & (1 << preset);
  }

 private:
  static uint8_t Checksum(const SettingsImage& image);
  // Returns false if there is no valid image at this address.
  static bool Read(const uint8_t* address, SettingsImage* image);
  // Returns false if the settings are not valid: they are not changed.
  static bool Apply(const SettingsImage& image);
  static void StartWriting(uint8_t* address);

  static void SavePage(uint8_t page);

  static uint8_t page_;
  static uint8_t page_position_;
  static uint8_t page_write_index_;

  // Image being written.
  static SettingsImage image_;
  static uint8_t* address_;
  static uint8_t write_index_;

  static bool save_pending_;
  static uint8_t pending_preset_save_;
  static uint8_t pending_preset_load_;
  static uint8_t used_presets_;

  DISALLOW_COPY_AND_ASSIGN(SettingsStorage);
};

extern SettingsStorage settings_storage;

}  // namespace module_tester

#endif  // MODULE_TESTER_SETTINGS_STORAGE_H_
