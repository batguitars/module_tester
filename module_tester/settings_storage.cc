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

#include "module_tester/settings_storage.h"

#include <avr/eeprom.h>

#include "module_tester/parameter.h"

namespace module_tester {

// To be changed when the layout of the settings changes.
static const uint8_t kSettingsMagic = 0xa2;

// After the CV calibration table (at most 42 bytes, at address 0).
static uint8_t* const kSettingsEepromAddress = (uint8_t*)(64);

/* static */
SettingsImage SettingsStorage::image_;

/* static */
uint8_t SettingsStorage::write_index_ = sizeof(SettingsImage);

/* static */
uint8_t SettingsStorage::Checksum() {
  const uint8_t* bytes = static_cast<const uint8_t*>(
      static_cast<const void*>(&image_));
  uint8_t checksum = 0x5a;
  for (uint8_t i = 0; i < sizeof(SettingsImage) - 1; ++i) {
    checksum = ((checksum << 1) | (checksum >> 7)) ^ bytes[i];
  }
  return checksum;
}

/* static */
void SettingsStorage::Load() {
  eeprom_read_block(&image_, kSettingsEepromAddress, sizeof(SettingsImage));
  if (image_.magic != kSettingsMagic || image_.checksum != Checksum()) {
    return;
  }
  SignalGeneratorSettings sg = signal_generator.data();
  FrequencyCounterSettings fc = frequency_counter.data();
  PulseCounterSettings pc = pulse_counter.data();
  *signal_generator.mutable_data() = image_.signal_generator;
  *frequency_counter.mutable_data() = image_.frequency_counter;
  *pulse_counter.mutable_data() = image_.pulse_counter;
  // The trim is a copy of a value of the calibration table; but it might not
  // match it, and must be valid to be checked with the other parameters.
  signal_generator.mutable_data()->cv_calibration = sg.cv_calibration;
  if (!parameter_manager.AllValid()) {
    *signal_generator.mutable_data() = sg;
    *frequency_counter.mutable_data() = fc;
    *pulse_counter.mutable_data() = pc;
  }
}

/* static */
void SettingsStorage::RequestSave() {
  image_.magic = kSettingsMagic;
  image_.signal_generator = signal_generator.data();
  image_.signal_generator.reset_confirm = 0;
  image_.frequency_counter = frequency_counter.data();
  image_.pulse_counter = pulse_counter.data();
  image_.checksum = Checksum();
  write_index_ = 0;
}

/* static */
void SettingsStorage::Tick() {
  if (write_index_ >= sizeof(SettingsImage) || !eeprom_is_ready()) {
    return;
  }
  const uint8_t* bytes = static_cast<const uint8_t*>(
      static_cast<const void*>(&image_));
  // Only writes the bytes which have changed.
  eeprom_update_byte(
      kSettingsEepromAddress + write_index_, bytes[write_index_]);
  ++write_index_;
}

/* extern */
SettingsStorage settings_storage;

}  // namespace module_tester
