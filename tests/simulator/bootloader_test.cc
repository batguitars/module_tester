// Tests of the MIDI bootloader, with the .syx file of the release.

#include <stdlib.h>

#include "tests/simulator/test.h"

typedef std::vector<uint8_t> Bytes;

static const size_t kBootloader = 0xfc00;

static Bytes ReadFile(const std::string& name) {
  Bytes bytes;
  FILE* file = fopen(name.c_str(), "rb");
  CHECK(file, "%s", name.c_str());
  int byte;
  while (file && (byte = fgetc(file)) != EOF) {
    bytes.push_back(byte);
  }
  if (file) {
    fclose(file);
  }
  return bytes;
}

static Bytes SavedData() {
  DacModel dac = { 0.013, -14, 19 };
  return CalibratedEeprom(dac);
}

// Switches the module on with the encoder pressed.
static void StartBootloader(Module* m) {
  m->SetSwitch(true);
  m->Run(200);
  m->SetSwitch(false);
  CHECK(m->leds() == 0x55, "%02x", m->leds());
  CHECK(m->num_resets() == 0, "the firmware was started");
}

static void Send(Module* m, const Bytes& syx) {
  for (size_t i = 0; i < syx.size(); ++i) {
    m->SendMidi(syx[i]);
    if (syx[i] == 0xf7) {
      m->Run(5);
    }
  }
}

static void CheckUpdated(Module* m, const Bytes& expected) {
  CHECK(m->WaitForText(">tempo       120", 4500), "%s", m->screen().c_str());
  // The end of the last page is filled with 0xff.
  Bytes flash = m->flash();
  int num_different = 0;
  for (size_t i = 0; i < flash.size(); ++i) {
    num_different += flash[i] != expected[i];
  }
  CHECK(num_different == 0, "%d bytes", num_different);
  // Only the current page is saved, after 2s, in the next byte of its table.
  Bytes saved = SavedData();
  saved[385] = 0;
  CHECK(m->eeprom() == saved || m->eeprom() == SavedData(),
      "the saved data has changed");
  // Started once, by the bootloader.
  CHECK(m->num_resets() == 1, "%d", m->num_resets());
  CHECK(m->num_spi_errors() == 0, "%d", m->num_spi_errors());
  CHECK(m->num_missed_interrupts() == 0, "%d", m->num_missed_interrupts());
}

static void TestBootloader() {
  // Not pressed: starts the firmware.
  Module m(chip, hex_file, SavedData());
  m.InstallBootloader(bootloader_file);
  Bytes expected = m.flash();
  CheckUpdated(&m, expected);

  // Over another firmware: random bytes.
  Bytes syx = ReadFile(syx_file);
  Bytes old(expected);
  srand(1);
  for (size_t i = 0; i < expected.size() && i < kBootloader; ++i) {
    old[i] = expected[i] == 0xff ? 0xff : rand();
  }
  Module updated(chip, hex_file, SavedData());
  updated.InstallBootloader(bootloader_file);
  updated.set_flash(old);
  StartBootloader(&updated);
  Send(&updated, syx);
  CheckUpdated(&updated, expected);
}

static void TestInterruptedUpdate() {
  Bytes syx = ReadFile(syx_file);
  Module m(chip, hex_file, SavedData());
  m.InstallBootloader(bootloader_file);
  Bytes expected = m.flash();
  StartBootloader(&m);
  // A page with a wrong checksum is not written.
  Bytes damaged(syx.begin(), syx.begin() + 523);
  CHECK(damaged.back() == 0xf7, "%02x", damaged.back());
  damaged[100] ^= 1;
  Send(&m, damaged);
  CHECK(m.flash() == expected, "a damaged page was written");
  // Half of the file, then the power is cut.
  Bytes half(syx.begin(), syx.begin() + syx.size() / 2);
  Send(&m, half);

  // The bootloader is still there for another try.
  Module restarted(chip, hex_file, m.eeprom());
  restarted.InstallBootloader(bootloader_file);
  restarted.set_flash(m.flash());
  StartBootloader(&restarted);
  Send(&restarted, syx);
  CheckUpdated(&restarted, expected);
}

const Test bootloader_tests[] = {
  { "bootloader", TestBootloader },
  { "interrupted update", TestInterruptedUpdate },
  { NULL, NULL }
};
