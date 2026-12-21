// Tests of the data saved in the EEPROM, in the simulator: settings, page,
// presets and CV calibration, after a restart, a power cut or an upgrade.

#include <math.h>
#include <stdlib.h>

#include <set>

#include "tests/simulator/test.h"

typedef std::vector<uint8_t> Bytes;

static const int kOldCalibration = 0;
static const int kSettings = 64;
static const int kPresets = 128;
static const int kPresetSize = 64;
static const int kImageSize = 42;  // Settings or preset, with its checksum.
static const int kPage = 384;
static const int kNumPageBytes = 32;
static const int kCalibration = 448;
static const int kNumPoints = 41;

static const DacModel ideal_dac = { 0, 0, 0 };

// Helpers ---------------------------------------------------------------------

static bool WaitForStart(Module* m) {
  // The boot screen, the title of the first page, then its lines.
  m->Run(3100);
  CHECK(m->screen().find_first_not_of(" |") != std::string::npos, "blank");
  return m->num_resets() == 0;
}

static void GoTo(Module* m, Button button, const std::string& title) {
  for (int i = 0; i < 6; ++i) {
    m->Press(button);
    if (m->line(0).compare(0, title.size(), title) == 0) {
      return;
    }
  }
  CHECK(false, "no page %s: %s", title.c_str(), m->screen().c_str());
}

// The selected line, for example ">tempo       120".
static std::string Line(Module* m, const std::string& name) {
  int row = m->SelectLine(name);
  return row < 0 ? "no line " + name : m->line(row);
}

static bool EndsWith(const std::string& text, const std::string& end) {
  return text.size() > end.size() &&
      text.compare(text.size() - end.size(), end.size(), end) == 0 &&
      (text[text.size() - end.size() - 1] == ' ' ||
       text[text.size() - end.size() - 1] == '>');
}

#define CHECK_LINE(m, name, value) \
  do { \
    std::string text = Line(m, name); \
    CHECK(EndsWith(text, value), "%s instead of %s", text.c_str(), \
        std::string(value).c_str()); \
  } while (0)

static void Set(Module* m, const char* name, const std::string& value) {
  CHECK(m->SetLine(name, value), "%s %s: %s", name, value.c_str(),
      m->screen().c_str());
}

static void SetTempo(Module* m, int tempo) {
  GoTo(m, BUTTON_CLOCK_OUT, "CLOCK");
  Set(m, "tempo", std::to_string(tempo));
}

static void CheckTempo(Module* m, int tempo) {
  GoTo(m, BUTTON_CLOCK_OUT, "CLOCK");
  CHECK_LINE(m, "tempo", std::to_string(tempo));
}

static void SelectSlot(Module* m, int slot) {
  CHECK(m->SelectLine("slot") >= 0, "%s", m->screen().c_str());
  m->Click();
  m->Turn(-4);
  m->Turn(slot - 1);
  m->Click();
  std::string name = "slot    " + std::to_string(slot);
  CHECK(m->screen().find(name) != std::string::npos, "%s",
      m->screen().c_str());
}

// Clicks on a line of PRESETS, and returns it.
static std::string ClickLine(Module* m, const std::string& name) {
  int row = m->SelectLine(name);
  if (row < 0) {
    return "no line " + name;
  }
  m->Click();
  return m->line(row);
}

static void SavePreset(Module* m, int slot) {
  GoTo(m, BUTTON_CLOCK_OUT, "PRESETS");
  SelectSlot(m, slot);
  std::string text = ClickLine(m, "save");
  CHECK(EndsWith(text, "saved"), "%s", text.c_str());
  m->WaitUntilSaved();
}

static void LoadPreset(Module* m, int slot) {
  GoTo(m, BUTTON_CLOCK_OUT, "PRESETS");
  SelectSlot(m, slot);
  std::string text = ClickLine(m, "load");
  CHECK(EndsWith(text, "loaded"), "slot %d: %s", slot, text.c_str());
  m->WaitUntilSaved();
}

static uint8_t Checksum(const Bytes& eeprom, int address) {
  uint8_t checksum = 0x5a;
  for (int i = 0; i < kImageSize - 1; ++i) {
    checksum = ((checksum << 1) | (checksum >> 7)) ^ eeprom[address + i];
  }
  return checksum;
}

static bool SameBytes(const Bytes& a, const Bytes& b, int start, int size) {
  return std::equal(a.begin() + start, a.begin() + start + size,
      b.begin() + start);
}

static int Trim(const Bytes& eeprom, int point) {
  int i = kCalibration + 1 + 2 * point;
  return int16_t(eeprom[i] | (eeprom[i + 1] << 8));
}

static void SetTrim(Bytes* eeprom, int point, int trim) {
  int i = kCalibration + 1 + 2 * point;
  (*eeprom)[i] = trim & 0xff;
  (*eeprom)[i + 1] = (trim >> 8) & 0xff;
}

static void CheckFixed(
    Module* m, const DacModel& dac, const char* level, double limit) {
  GoTo(m, BUTTON_CV_OUT, "CV");
  Set(m, "mode", "fixed");
  Set(m, "level", level);
  double error = m->MeasureCv(dac) - atof(level) * 1000;
  CHECK(fabs(error) < limit, "%s: %.2fmV", level, error);
}

// Settings --------------------------------------------------------------------

static void TestSettings() {
  Module m(chip, hex_file);
  WaitForStart(&m);
  SetTempo(&m, 133);
  GoTo(&m, BUTTON_CLOCK_OUT, "SETUP");
  Set(&m, "chan.", "7");
  // Both share a byte.
  Set(&m, "saver", "blank");
  Set(&m, "delay", "2min");
  GoTo(&m, BUTTON_CV_OUT, "CV");
  Set(&m, "mode", "fixed");
  Set(&m, "level", "+2.10V");
  GoTo(&m, BUTTON_AUDIO_OUT, "AUDIO");
  Set(&m, "shape", "saw");
  m.Run(2500);  // The page is saved after 2s.
  m.WaitUntilSaved();
  CheckHealth(m, "settings");

  Module restarted(chip, hex_file, m.eeprom());
  WaitForStart(&restarted);
  CHECK(restarted.leds() == m.leds(), "%02x", restarted.leds());
  CHECK_LINE(&restarted, "shape", "saw");
  double voltage = restarted.MeasureCv(ideal_dac);
  CHECK(fabs(voltage - 2100) < 1.5, "%.2fmV", voltage);
  // Nothing to write.
  restarted.Run(2500);
  CHECK(restarted.num_eeprom_writes() == 0, "%d",
      restarted.num_eeprom_writes());
  CheckTempo(&restarted, 133);
  GoTo(&restarted, BUTTON_CLOCK_OUT, "SETUP");
  CHECK_LINE(&restarted, "chan.", "7");
  CHECK_LINE(&restarted, "saver", "blank");
  CHECK_LINE(&restarted, "delay", "2min");
  GoTo(&restarted, BUTTON_CV_OUT, "CV");
  CHECK_LINE(&restarted, "mode", "fixed");
  CHECK_LINE(&restarted, "level", "+2.10V");

  // An edit which is not finished is not saved.
  GoTo(&restarted, BUTTON_CLOCK_OUT, "CLOCK");
  restarted.SelectLine("tempo");
  restarted.Click();
  restarted.Turn(5);
  CHECK(restarted.line(0).find("138") != std::string::npos, "%s",
      restarted.screen().c_str());
  restarted.WaitUntilSaved();
  Module again(chip, hex_file, restarted.eeprom());
  WaitForStart(&again);
  CheckTempo(&again, 133);
  CheckHealth(restarted, "settings after a restart");
}

static void TestReset() {
  Bytes eeprom = CalibratedEeprom(ideal_dac);
  for (int i = 0; i < kNumPoints; ++i) {
    SetTrim(&eeprom, i, 8 + i);
  }
  Module m(chip, hex_file, eeprom);
  WaitForStart(&m);
  SetTempo(&m, 77);
  SavePreset(&m, 2);
  GoTo(&m, BUTTON_CLOCK_OUT, "SETUP");
  std::string text = ClickLine(&m, "reset");
  CHECK(EndsWith(text, "sure?"), "%s", text.c_str());
  CheckTempo(&m, 77);  // Leaving the page cancels.
  GoTo(&m, BUTTON_CLOCK_OUT, "SETUP");
  ClickLine(&m, "reset");
  m.Click();
  m.WaitUntilSaved();
  Module restarted(chip, hex_file, m.eeprom());
  WaitForStart(&restarted);
  CheckTempo(&restarted, 120);
  LoadPreset(&restarted, 2);
  CheckTempo(&restarted, 77);
  CHECK(SameBytes(restarted.eeprom(), eeprom, kCalibration, 83),
      "calibration");
  CheckHealth(restarted, "reset");
}

static void TestDamagedSettings() {
  Module m(chip, hex_file);
  WaitForStart(&m);
  SetTempo(&m, 99);
  SavePreset(&m, 1);
  m.WaitUntilSaved();
  Bytes good = m.eeprom();
  CHECK(good[kSettings] == 0xa2, "magic %02x", good[kSettings]);
  CHECK(good[kSettings + kImageSize - 1] == Checksum(good, kSettings),
      "checksum");
  for (int i = 0; i < 6; ++i) {
    Bytes eeprom(good);
    static const int damaged[] = { 0, 1, 14, 27, kImageSize - 1 };
    if (i < 5) {
      eeprom[kSettings + damaged[i]] ^= 0x10;
      eeprom[kPresets + damaged[i]] ^= 0x10;
    } else {
      // Out of range, but with the right checksum: the mode of the CV.
      for (int address = kSettings; address <= kPresets; address += 64) {
        for (int j = 1; j < kImageSize - 1; ++j) {
          eeprom[address + j] = 0xee;
        }
        eeprom[address + kImageSize - 1] = Checksum(eeprom, address);
      }
    }
    Module damaged_module(chip, hex_file, eeprom);
    WaitForStart(&damaged_module);
    CheckTempo(&damaged_module, 120);
    GoTo(&damaged_module, BUTTON_CLOCK_OUT, "PRESETS");
    std::string text = ClickLine(&damaged_module, "load");
    damaged_module.WaitUntilSaved();
    if (i < 5) {
      CHECK(EndsWith(text, "empty"), "%s", text.c_str());
    }
    CheckTempo(&damaged_module, 120);
    CheckHealth(damaged_module, "damaged settings");
  }
}

static void TestPage() {
  static const Button buttons[] = {
    BUTTON_CV_OUT, BUTTON_GATE_IN, BUTTON_GATE_OUT
  };
  Module m(chip, hex_file);
  WaitForStart(&m);
  m.Run(2500);
  std::set<int> positions;
  int num_writes = m.num_eeprom_writes();
  // Not saved when only passing through.
  for (int i = 0; i < 3; ++i) {
    m.Press(buttons[i]);
    m.Run(500);
  }
  CHECK(m.num_eeprom_writes() == num_writes, "%d", m.num_eeprom_writes());
  for (int i = 0; i < 3; ++i) {
    m.Press(buttons[i]);
    m.Run(2500);
    std::string screen = m.screen();
    uint8_t leds = m.leds();
    int used = 0;
    for (int j = 0; j < kNumPageBytes; ++j) {
      if (m.eeprom()[kPage + j] != 0xff) {
        ++used;
        positions.insert(j);
      }
    }
    CHECK(used == 1, "%d", used);
    Module restarted(chip, hex_file, m.eeprom());
    WaitForStart(&restarted);
    CHECK(restarted.leds() == leds, "%02x", restarted.leds());
    CHECK(restarted.screen() == screen, "%s", restarted.screen().c_str());
  }
  // To spread the wear.
  CHECK(positions.size() == 3, "%d", int(positions.size()));
  CheckHealth(m, "page");
}

// Presets ---------------------------------------------------------------------

static void TestPresets() {
  static const int tempos[] = { 61, 92, 143, 174 };
  Module m(chip, hex_file);
  WaitForStart(&m);
  GoTo(&m, BUTTON_CLOCK_OUT, "PRESETS");
  std::string text = ClickLine(&m, "load");
  CHECK(EndsWith(text, "empty"), "%s", text.c_str());
  for (int i = 0; i < 4; ++i) {
    SetTempo(&m, tempos[i]);
    SavePreset(&m, i + 1);
  }
  CHECK(SameBytes(m.eeprom(), Bytes(2048, 0xff), kCalibration, 83),
      "calibration");

  Module restarted(chip, hex_file, m.eeprom());
  WaitForStart(&restarted);
  for (int i = 0; i < 4; ++i) {
    LoadPreset(&restarted, i + 1);
    CheckTempo(&restarted, tempos[i]);
  }
  LoadPreset(&restarted, 2);
  Bytes before = restarted.eeprom();
  // Asks before overwriting; turning the encoder cancels.
  SetTempo(&restarted, 55);
  GoTo(&restarted, BUTTON_CLOCK_OUT, "PRESETS");
  text = ClickLine(&restarted, "save");
  CHECK(EndsWith(text, "sure?"), "%s", text.c_str());
  restarted.Turn(-1);
  restarted.WaitUntilSaved();
  CHECK(SameBytes(restarted.eeprom(), before, kPresets, 256), "cancelled");
  ClickLine(&restarted, "save");
  restarted.Click();
  restarted.WaitUntilSaved();
  Bytes after = restarted.eeprom();
  CHECK(after[kPresets + kPresetSize + 1] == 55, "%d",
      after[kPresets + kPresetSize + 1]);
  // The other ones are not changed.
  CHECK(SameBytes(after, before, kPresets, kPresetSize), "slot 1");
  CHECK(SameBytes(after, before, kPresets + 2 * kPresetSize, 2 * kPresetSize),
      "slots 3 and 4");
  // The loaded preset is also the current settings after a restart.
  LoadPreset(&restarted, 3);
  Module again(chip, hex_file, restarted.eeprom());
  WaitForStart(&again);
  CheckTempo(&again, tempos[2]);
  CheckHealth(restarted, "presets");
}

// Power cuts ------------------------------------------------------------------

// All the contents of the EEPROM during the next writes.
static std::vector<Bytes> PowerCuts(Module* m) {
  std::vector<Bytes> cuts;
  int idle = 0;
  while (idle < 100) {
    Bytes bytes = m->EepromAfterPowerCut();
    if (cuts.empty() || cuts.back() != bytes) {
      cuts.push_back(bytes);
      idle = 0;
    }
    m->Run(1);
    ++idle;
  }
  return cuts;
}

// Some of them, with the first and last ones.
static std::vector<Bytes> Sample(const std::vector<Bytes>& cuts, size_t n) {
  if (cuts.size() <= n) {
    return cuts;
  }
  std::vector<Bytes> sample;
  for (size_t i = 0; i < n; ++i) {
    sample.push_back(cuts[i * (cuts.size() - 1) / (n - 1)]);
  }
  return sample;
}

static void TestPowerCutPreset() {
  DacModel dac = { 0.013, -14, 19 };
  Module m(chip, hex_file, CalibratedEeprom(dac));
  WaitForStart(&m);
  SetTempo(&m, 61);
  SavePreset(&m, 1);
  SetTempo(&m, 92);
  m.WaitUntilSaved();
  GoTo(&m, BUTTON_CLOCK_OUT, "PRESETS");
  SelectSlot(&m, 2);
  m.WaitUntilSaved();
  m.SelectLine("save");
  // The number of the page is saved after 2 seconds.
  m.Run(2200);
  m.WaitUntilSaved();
  Bytes before = m.eeprom();
  m.SetSwitch(true);
  std::vector<Bytes> cuts = PowerCuts(&m);
  m.SetSwitch(false);
  CHECK(cuts.size() > kImageSize, "%d", int(cuts.size()));
  for (size_t i = 0; i < cuts.size(); ++i) {
    // Only this slot is written.
    Bytes bytes(cuts[i]);
    for (int j = 0; j < kPresetSize; ++j) {
      bytes[kPresets + kPresetSize + j] = before[kPresets + kPresetSize + j];
    }
    CHECK(bytes == before, "cut %d", int(i));
  }
  std::vector<Bytes> sample = Sample(cuts, 6);
  for (size_t i = 0; i < sample.size(); ++i) {
    Module restarted(chip, hex_file, sample[i]);
    WaitForStart(&restarted);
    CheckTempo(&restarted, 92);
    GoTo(&restarted, BUTTON_CLOCK_OUT, "PRESETS");
    SelectSlot(&restarted, 2);
    bool complete = i == sample.size() - 1;
    CHECK_LINE(&restarted, "slot", complete ? "used" : "empty");
    LoadPreset(&restarted, 1);
    CheckTempo(&restarted, 61);
    CheckHealth(restarted, "power cut, preset");
  }
}

static void TestPowerCutSettings() {
  Module m(chip, hex_file);
  WaitForStart(&m);
  SetTempo(&m, 61);
  SavePreset(&m, 1);
  m.SelectLine("slot");
  GoTo(&m, BUTTON_CLOCK_OUT, "CLOCK");
  m.SelectLine("tempo");
  m.Click();
  m.Turn(20);
  m.WaitUntilSaved();
  m.SetSwitch(true);
  std::vector<Bytes> cuts = PowerCuts(&m);
  m.SetSwitch(false);
  CHECK(cuts.size() > 2, "%d", int(cuts.size()));
  for (size_t i = 0; i < cuts.size(); ++i) {
    Module restarted(chip, hex_file, cuts[i]);
    WaitForStart(&restarted);
    // The default settings, when only a part was written.
    CheckTempo(&restarted, i == 0 ? 61 : (i == cuts.size() - 1 ? 81 : 120));
    LoadPreset(&restarted, 1);
    CheckTempo(&restarted, 61);
    CheckHealth(restarted, "power cut, settings");
  }
}

// CV calibration --------------------------------------------------------------

// As a user with a voltmeter: turns the encoder until the voltage is right.
static void TrimPoint(Module* m, const DacModel& dac, double target) {
  double error = m->MeasureCv(dac, 20) - target;
  for (int i = 0; i < 4 && fabs(error) > 0.2; ++i) {
    m->Turn(int(floor(-error / 0.375 + 0.5)));
    error = m->MeasureCv(dac, 20) - target;
  }
  CHECK(fabs(error) < 0.4, "%.0fmV: %.2fmV", target, error);
}

static void TestGuide() {
  static const char* const levels[] = {
    "-4.95V", "-1.90V", "-0.35V", "0.00V", "+0.40V", "+2.10V", "+4.35V"
  };
  // Small errors, for short turns.
  static const DacModel dac = { 0.002, -3, 19 };
  Module m(chip, hex_file);
  WaitForStart(&m);
  GoTo(&m, BUTTON_CV_OUT, "CALIBRATE");
  std::string text = Line(&m, "guide");
  CHECK(text.find("41 unset") != std::string::npos, "%s", text.c_str());
  m.Click();
  // From 0V up to +5V, then from -5V.
  for (int i = 0; i < kNumPoints; ++i) {
    int point = (20 + i) % kNumPoints;
    char expected[17];
    int voltage = (point - 20) * 25;
    sprintf(expected, "cal %2d/41 %s%d.%02dV", i + 1,
        voltage < 0 ? "-" : (voltage ? "+" : " "), abs(voltage) / 100,
        abs(voltage) % 100);
    CHECK(m.line(0).compare(0, std::string(expected).size(), expected) == 0,
        "%s instead of %s", m.screen().c_str(), expected);
    TrimPoint(&m, dac, voltage * 10);
    m.Click();
  }
  CHECK(m.line(0).find("guide") == 1, "%s", m.screen().c_str());
  m.WaitUntilSaved();
  Bytes expected = CalibratedEeprom(dac);
  Bytes eeprom = m.eeprom();
  CHECK(eeprom[kCalibration] == 0xdc, "magic %02x", eeprom[kCalibration]);
  for (int i = 0; i < kNumPoints; ++i) {
    CHECK(abs(Trim(eeprom, i) - Trim(expected, i)) <= 1, "point %d: %d, %d",
        i, Trim(eeprom, i), Trim(expected, i));
  }
  Module restarted(chip, hex_file, eeprom);
  WaitForStart(&restarted);
  for (size_t i = 0; i < sizeof(levels) / sizeof(levels[0]); ++i) {
    CheckFixed(&restarted, dac, levels[i], 1.5);
  }
  CheckFixed(&m, dac, "+0.40V", 1.5);
  CheckHealth(m, "calibration guide");
  CheckHealth(restarted, "calibration guide");
}

static void TestInterruptedGuide() {
  static const DacModel dac = { 0.002, 5, 0 };
  Module m(chip, hex_file);
  WaitForStart(&m);
  GoTo(&m, BUTTON_CV_OUT, "CALIBRATE");
  Set(&m, "cal pt", "+1.00V");
  m.SelectLine("guide");
  m.Click();
  TrimPoint(&m, dac, 1000);
  m.Click();
  TrimPoint(&m, dac, 1250);
  m.Click();
  // Stops at the third point.
  m.Press(BUTTON_CV_OUT);
  m.WaitUntilSaved();
  Module restarted(chip, hex_file, m.eeprom());
  WaitForStart(&restarted);
  GoTo(&restarted, BUTTON_CV_OUT, "CALIBRATE");
  std::string text = Line(&restarted, "guide");
  CHECK(text.find("39 unset") != std::string::npos, "%s", text.c_str());
  CHECK_LINE(&restarted, "cal pt", "+1.50V");
  CheckFixed(&restarted, dac, "+1.00V", 0.5);
  CheckFixed(&restarted, dac, "+1.25V", 0.5);

  // A single point. Cancelling restores its trim.
  GoTo(&restarted, BUTTON_CV_OUT, "CALIBRATE");
  Set(&restarted, "cal pt", "+1.00V");
  int trim = Trim(restarted.eeprom(), 24);
  restarted.SelectLine("trim");
  restarted.Click();
  restarted.Turn(9);
  restarted.Press(BUTTON_CV_OUT);
  restarted.WaitUntilSaved();
  CHECK(Trim(restarted.eeprom(), 24) == trim, "%d instead of %d",
      Trim(restarted.eeprom(), 24), trim);
  CheckHealth(restarted, "interrupted guide");
}

// A table of older versions, in whole DAC codes.
static Bytes OldCalibrationEeprom(const DacModel& dac, uint8_t magic) {
  Bytes eeprom(2048, 0xff);
  eeprom[kOldCalibration] = magic;
  for (int i = 0; i < kNumPoints; ++i) {
    double target = (i - 20) * 250.0;
    double error = dac.Output(2048 - target / 3) - target;
    eeprom[kOldCalibration + 1 + i] = 128 + int(floor(-error / 3 + 0.5));
  }
  return eeprom;
}

static void TestOldCalibration() {
  static const DacModel dac = { 0.013, -14, 0 };
  static const char* const levels[] = { "-5.00V", "-1.90V", "0.00V", "+4.35V" };
  Bytes old = OldCalibrationEeprom(dac, 0xcc);
  Module m(chip, hex_file, old);
  WaitForStart(&m);
  // To the nearest DAC code, and up to 1 code for rounding.
  for (int i = 0; i < 4; ++i) {
    CheckFixed(&m, dac, levels[i], 2);
  }
  // Only converted in the EEPROM with the next change.
  CHECK(m.eeprom()[kCalibration] == 0xff, "%02x", m.eeprom()[kCalibration]);
  GoTo(&m, BUTTON_CV_OUT, "CALIBRATE");
  // The table is saved at the end of the edit of a point or of a trim.
  m.SelectLine("cal pt");
  m.Click();
  m.Turn(4);
  m.WaitUntilSaved();
  m.SetSwitch(true);
  std::vector<Bytes> cuts = PowerCuts(&m);
  m.SetSwitch(false);
  CHECK(cuts.front()[kCalibration] == 0xff, "%02x",
      cuts.front()[kCalibration]);
  CHECK(cuts.size() > 60, "%d", int(cuts.size()));
  m.SelectLine("trim");
  m.Click();
  m.Turn(1);
  m.Click();
  m.WaitUntilSaved();
  Bytes eeprom = m.eeprom();
  CHECK(eeprom[kCalibration] == 0xdc, "%02x", eeprom[kCalibration]);
  for (int i = 0; i < kNumPoints; ++i) {
    int trim = (old[kOldCalibration + 1 + i] - 128) * 8 + (i == 24);
    CHECK(Trim(eeprom, i) == trim, "point %d: %d instead of %d", i,
        Trim(eeprom, i), trim);
  }
  // Still there for older versions.
  CHECK(SameBytes(eeprom, old, kOldCalibration, 42), "old table");

  // The first new table is only used once it is complete.
  std::vector<Bytes> sample = Sample(cuts, 5);
  for (size_t i = 0; i < sample.size(); ++i) {
    Module restarted(chip, hex_file, sample[i]);
    WaitForStart(&restarted);
    CheckFixed(&restarted, dac, "-1.50V", 2);
    CheckHealth(restarted, "power cut, calibration");
  }
}

static void TestInvalidCalibration() {
  static const DacModel dac = { 0.013, -14, 0 };
  // Tables with other spacings, of the first version, and damaged ones.
  for (int i = 0; i < 6; ++i) {
    Bytes eeprom(2048, 0xff);
    if (i < 3) {
      static const uint8_t magic[] = { 0xca, 0xcb, 0xcd };
      eeprom = OldCalibrationEeprom(dac, magic[i]);
    } else if (i == 3) {
      eeprom = OldCalibrationEeprom(dac, 0xcc);
      eeprom[kOldCalibration + 9] = 0;
    } else {
      eeprom = CalibratedEeprom(dac);
      if (i == 4) {
        SetTrim(&eeprom, 12, 1017);
      } else {
        SetTrim(&eeprom, 40, -1017);
      }
    }
    Module m(chip, hex_file, eeprom);
    WaitForStart(&m);
    GoTo(&m, BUTTON_CV_OUT, "CALIBRATE");
    std::string text = Line(&m, "guide");
    CHECK(text.find("41 unset") != std::string::npos, "%d: %s", i,
        text.c_str());
    CheckFixed(&m, ideal_dac, "+1.10V", 1.5);
    CheckHealth(m, "invalid calibration");
  }
  // The new table is used first, unless it is damaged.
  DacModel other = { -0.01, 20, 0 };
  Bytes eeprom = OldCalibrationEeprom(dac, 0xcc);
  Bytes calibrated = CalibratedEeprom(other);
  std::copy(calibrated.begin() + kCalibration, calibrated.end(),
      eeprom.begin() + kCalibration);
  Module m(chip, hex_file, eeprom);
  WaitForStart(&m);
  CheckFixed(&m, other, "+1.10V", 1.5);
  SetTrim(&eeprom, 3, 2000);
  Module damaged(chip, hex_file, eeprom);
  WaitForStart(&damaged);
  CheckFixed(&damaged, dac, "+1.10V", 2);
}

// Upgrades --------------------------------------------------------------------

// Saved by the firmware of the release v1.1. If this test fails because the
// layout of the settings has changed, change kSettingsMagic too, so that the
// old ones are ignored; or convert them.
static const uint8_t kV11Settings[] = {
  0xa2, 0x63, 0x03, 0x02, 0x00, 0x06, 0x07, 0x00, 0x00, 0x00, 0x06, 0x02,
  0x00, 0x03, 0x45, 0x00, 0x00, 0x14, 0x80, 0x64, 0x03, 0x08, 0x00, 0x00,
  0x00, 0x01, 0x00, 0x01, 0x32, 0x00, 0x08, 0x08, 0x14, 0x01, 0x00, 0x14,
  0x00, 0x00, 0x00, 0x01, 0x01, 0xb7,
};
static const uint8_t kV11Preset[] = {
  0xa2, 0x7a, 0x01, 0x04, 0x00, 0x08, 0x07, 0x00, 0x00, 0x09, 0x08, 0x04,
  0x00, 0x02, 0x47, 0x03, 0x00, 0x14, 0x80, 0x66, 0x06, 0x0a, 0x01, 0x00,
  0x05, 0x02, 0x06, 0x04, 0x34, 0x01, 0x0a, 0x06, 0x11, 0x08, 0x02, 0x11,
  0x09, 0x00, 0x00, 0x01, 0x01, 0x26,
};

static const struct {
  Button button;
  const char* page;
  const char* name;
  const char* value;
} v1_1_preset_lines[] = {
  { BUTTON_CLOCK_OUT, "CLOCK", "tempo", "122" },
  { BUTTON_CLOCK_OUT, "CLOCK", "resol.", "4 ppqn" },
  { BUTTON_CLOCK_OUT, "CLOCK", "divide", "4" },
  { BUTTON_CLOCK_OUT, "CLOCK", "swing", "52" },
  { BUTTON_CLOCK_OUT, "CLOCK", "pulse", "5%" },
  { BUTTON_GATE_OUT, "GATE", "period", "5s" },
  { BUTTON_GATE_OUT, "GATE", "pulse", "50%" },
  { BUTTON_GATE_OUT, "GATE", "source", "cv step" },
  { BUTTON_GATE_OUT, "GATE", "midi", "off" },
  { BUTTON_GATE_OUT, "PATTERN", "steps", "10" },
  { BUTTON_GATE_OUT, "PATTERN", "fills", "6" },
  { BUTTON_GATE_OUT, "PATTERN", "prob.", "85%" },
  { BUTTON_GATE_OUT, "BURST", "burst", "8" },
  { BUTTON_CV_OUT, "CV", "mode", "min.scl" },
  { BUTTON_CV_OUT, "CV", "level", "--" },
  { BUTTON_CV_OUT, "CV", "period", "5s" },
  { BUTTON_CV_OUT, "CV", "range", "--" },
  { BUTTON_CV_OUT, "CV", "glide", "50ms" },
  { BUTTON_CV_OUT, "CV", "midi", "off" },
  { BUTTON_CV_OUT, "NOTES", "root", "F" },
  { BUTTON_CV_OUT, "NOTES", "octave", "2" },
  { BUTTON_CV_OUT, "NOTES", "random", "on" },
  { BUTTON_CV_OUT, "NOTES", "step", "period" },
  { BUTTON_AUDIO_OUT, "AUDIO", "shape", "triangle" },
  { BUTTON_AUDIO_OUT, "AUDIO", "freq.", "--" },
  { BUTTON_AUDIO_OUT, "AUDIO", "level", "85%" },
  { BUTTON_AUDIO_OUT, "AUDIO", "sweep", "2s" },
  { BUTTON_AUDIO_OUT, "AUDIO", "midi", "off" },
  { BUTTON_AUDIO_OUT, "ENVELOPE", "envel.", "att/dec" },
  { BUTTON_AUDIO_OUT, "ENVELOPE", "attack", "100ms" },
  { BUTTON_AUDIO_OUT, "ENVELOPE", "decay", "2s" },
  { BUTTON_CLOCK_OUT, "SETUP", "midi", "off" },
  { BUTTON_CLOCK_OUT, "SETUP", "chan.", "9" },
};

static void TestUpgrade() {
  static const DacModel dac = { 0.013, -14, 19 };
  Bytes eeprom = CalibratedEeprom(dac);
  std::copy(kV11Settings, kV11Settings + kImageSize,
      eeprom.begin() + kSettings);
  std::copy(kV11Preset, kV11Preset + kImageSize, eeprom.begin() + kPresets);
  Module m(chip, hex_file, eeprom);
  WaitForStart(&m);
  CheckTempo(&m, 99);
  CheckFixed(&m, dac, "+4.35V", 1.5);
  LoadPreset(&m, 1);
  const char* page = "";
  for (size_t i = 0;
      i < sizeof(v1_1_preset_lines) / sizeof(v1_1_preset_lines[0]); ++i) {
    if (std::string(page) != v1_1_preset_lines[i].page) {
      page = v1_1_preset_lines[i].page;
      GoTo(&m, v1_1_preset_lines[i].button, page);
    }
    CHECK_LINE(&m, v1_1_preset_lines[i].name, v1_1_preset_lines[i].value);
  }
  // The menu shows the right bytes; the output must use the same ones. It plays
  // a minor scale of 2 octaves, from F: 1V + 5 semitones. The notes are random,
  // 3 per second: wait for long enough to get all of them.
  m.ClearDacWords();
  m.Run(30000);
  double lowest = 1e9;
  double highest = -1e9;
  for (size_t i = 0; i < m.dac_words().size(); ++i) {
    if (m.dac_words()[i].is_cv()) {
      double voltage = dac.Output(m.dac_words()[i].code());
      lowest = fmin(lowest, voltage);
      highest = fmax(highest, voltage);
    }
  }
  printf("  scale from %.0fmV to %.0fmV\n", lowest, highest);
  CHECK(fabs(lowest - 1416.7) < 5, "%.1fmV", lowest);
  CHECK(highest > 2500 && highest < 3421.7, "%.1fmV", highest);
  CHECK(SameBytes(m.eeprom(), eeprom, kCalibration, 83), "calibration");
  CheckHealth(m, "upgrade");
}

const Test saved_data_tests[] = {
  { "settings", TestSettings },
  { "reset", TestReset },
  { "damaged settings", TestDamagedSettings },
  { "page", TestPage },
  { "presets", TestPresets },
  { "power cut, preset", TestPowerCutPreset },
  { "power cut, settings", TestPowerCutSettings },
  { "calibration guide", TestGuide },
  { "interrupted guide", TestInterruptedGuide },
  { "old calibration", TestOldCalibration },
  { "invalid calibration", TestInvalidCalibration },
  { "upgrade", TestUpgrade },
  { NULL, NULL }
};
