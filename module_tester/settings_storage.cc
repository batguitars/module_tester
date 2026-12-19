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

// After the old CV calibration table (at most 42 bytes, at address 0). The
// current one is at address 448, after the page bytes.
static uint8_t* const kSettingsEepromAddress = (uint8_t*)(64);

// After the current settings.
static uint8_t* const kPresetsEepromAddress = (uint8_t*)(128);
static const uint8_t kPresetEepromSize = 64;
static const uint8_t kNoPreset = 0xff;

// After the presets. The last sub-page changes often: each time, it is written
// to the next byte, and the others are erased, to spread the wear.
static uint8_t* const kPageEepromAddress = (uint8_t*)(384);
static const uint8_t kNumPageBytes = 32;
static const uint8_t kNoPage = 0xff;

/* static */
SettingsImage SettingsStorage::image_;

/* static */
uint8_t SettingsStorage::write_index_ = sizeof(SettingsImage);

/* static */
uint8_t* SettingsStorage::address_;

/* static */
uint8_t SettingsStorage::page_ = kNoPage;

/* static */
uint8_t SettingsStorage::page_position_;

/* static */
uint8_t SettingsStorage::page_write_index_ = kNumPageBytes;

/* static */
bool SettingsStorage::save_pending_;

/* static */
uint8_t SettingsStorage::pending_preset_save_ = kNoPreset;

/* static */
uint8_t SettingsStorage::pending_preset_load_ = kNoPreset;

/* static */
uint8_t SettingsStorage::used_presets_;

static inline uint8_t* PresetAddress(uint8_t preset) {
  return kPresetsEepromAddress + preset * kPresetEepromSize;
}

/* static */
uint8_t SettingsStorage::Checksum(const SettingsImage& image) {
  // Compile-time check that a preset fits.
  typedef char SizeCheck[sizeof(SettingsImage) <= kPresetEepromSize ? 1 : -1]
      __attribute__((unused));
  const uint8_t* bytes = static_cast<const uint8_t*>(
      static_cast<const void*>(&image));
  uint8_t checksum = 0x5a;
  for (uint8_t i = 0; i < sizeof(SettingsImage) - 1; ++i) {
    checksum = ((checksum << 1) | (checksum >> 7)) ^ bytes[i];
  }
  return checksum;
}

/* static */
bool SettingsStorage::Read(const uint8_t* address, SettingsImage* image) {
  eeprom_read_block(image, address, sizeof(SettingsImage));
  return image->magic == kSettingsMagic && image->checksum == Checksum(*image);
}

/* static */
bool SettingsStorage::Apply(const SettingsImage& image) {
  SignalGeneratorSettings sg = signal_generator.data();
  FrequencyCounterSettings fc = frequency_counter.data();
  PulseCounterSettings pc = pulse_counter.data();
  *signal_generator.mutable_data() = image.signal_generator;
  *frequency_counter.mutable_data() = image.frequency_counter;
  *pulse_counter.mutable_data() = image.pulse_counter;
  // The calibration point is not part of a preset, and the trim is unused
  // (the trims are in the calibration table, at address 448).
  signal_generator.mutable_data()->cv_calibration = sg.cv_calibration;
  if (!parameter_manager.AllValid()) {
    *signal_generator.mutable_data() = sg;
    *frequency_counter.mutable_data() = fc;
    *pulse_counter.mutable_data() = pc;
    return false;
  }
  return true;
}

/* static */
void SettingsStorage::Load() {
  SettingsImage image;
  for (uint8_t i = 0; i < kNumPresets; ++i) {
    if (Read(PresetAddress(i), &image)) {
      used_presets_ |= 1 << i;
    }
  }
  if (Read(kSettingsEepromAddress, &image) && Apply(image)) {
    // To resume the calibration guide. Apply() keeps the current point.
    signal_generator.mutable_data()->cv_calibration.point =
        image.signal_generator.cv_calibration.point;
    signal_generator.SyncCalibration();
  }
}

/* static */
void SettingsStorage::StartWriting(uint8_t* address) {
  image_.magic = kSettingsMagic;
  image_.signal_generator = signal_generator.data();
  image_.signal_generator.reset_confirm = 0;
  image_.frequency_counter = frequency_counter.data();
  image_.pulse_counter = pulse_counter.data();
  image_.checksum = Checksum(image_);
  address_ = address;
  write_index_ = 0;
}

/* static */
void SettingsStorage::RequestSave() {
  if (write_index_ < sizeof(SettingsImage) &&
      address_ != kSettingsEepromAddress) {
    // Let the preset be written first.
    save_pending_ = true;
  } else {
    StartWriting(kSettingsEepromAddress);
  }
}

/* static */
void SettingsStorage::RequestSavePreset(uint8_t preset) {
  pending_preset_save_ = preset;
  used_presets_ |= 1 << preset;
}

/* static */
void SettingsStorage::RequestLoadPreset(uint8_t preset) {
  pending_preset_load_ = preset;
}

/* static */
void SettingsStorage::Tick() {
  if (!eeprom_is_ready()) {
    return;
  }
  if (write_index_ < sizeof(SettingsImage)) {
    const uint8_t* bytes = static_cast<const uint8_t*>(
        static_cast<const void*>(&image_));
    // Only writes the bytes which have changed.
    eeprom_update_byte(address_ + write_index_, bytes[write_index_]);
    ++write_index_;
  } else if (pending_preset_save_ != kNoPreset) {
    StartWriting(PresetAddress(pending_preset_save_));
    pending_preset_save_ = kNoPreset;
  } else if (pending_preset_load_ != kNoPreset) {
    SettingsImage image;
    if (Read(PresetAddress(pending_preset_load_), &image) && Apply(image)) {
      // The notes being played might be on another channel.
      signal_generator.AllNotesOff();
      // These are now the current settings.
      save_pending_ = true;
    }
    pending_preset_load_ = kNoPreset;
  } else if (save_pending_) {
    save_pending_ = false;
    StartWriting(kSettingsEepromAddress);
  } else if (page_write_index_ < kNumPageBytes) {
    // Starts with the new byte. Only writes the bytes which have changed.
    uint8_t i = (page_position_ + page_write_index_) % kNumPageBytes;
    eeprom_update_byte(
        kPageEepromAddress + i, page_write_index_ ? kNoPage : page_);
    ++page_write_index_;
  }
}

/* static */
uint8_t SettingsStorage::LoadPage() {
  for (uint8_t i = 0; i < kNumPageBytes; ++i) {
    uint8_t page = eeprom_read_byte(kPageEepromAddress + i);
    if (page != kNoPage) {
      page_ = page;
      page_position_ = i;
      break;
    }
  }
  return page_;
}

/* static */
void SettingsStorage::SavePage(uint8_t page) {
  page_ = page;
  page_position_ = (page_position_ + 1) % kNumPageBytes;
  page_write_index_ = 0;
}

/* extern */
SettingsStorage settings_storage;

}  // namespace module_tester
