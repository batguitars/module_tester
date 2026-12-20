// Tests of the complete firmware in the simulator: startup, screen, buttons,
// words sent to the DAC, "fixed" voltages, and CPU time.

#include <math.h>
#include <stdlib.h>

#include "tests/simulator/test.h"

static void TestStartup() {
  Module m(chip, hex_file);
  CHECK(m.WaitForText("CLOCK        1/3"), "%s", m.screen().c_str());
  CHECK(m.WaitForText(">tempo       120"), "%s", m.screen().c_str());
  // Nothing was saved.
  std::vector<uint8_t> eeprom = m.eeprom();
  for (size_t i = 0; i < 384; ++i) {
    CHECK(eeprom[i] == 0xff, "address %d: %02x", int(i), eeprom[i]);
  }
  CheckHealth(m, "startup");
}

// Name, version and chip, for 1.5s.
static void TestBootScreen() {
  std::string name = chip == "atmega644p" ? "644P" : " 644";
  {
    Module m(chip, hex_file);
    CHECK(m.WaitForText("Forestcaver 2026"), "%s", m.screen().c_str());
    m.Run(50);
    std::string version = m.line(1);
    printf("  %s\n", m.screen().c_str());
    CHECK(version.size() == 16 && version[0] != ' ' &&
        version.substr(11) == " " + name, "%s", version.c_str());
    // The outputs don't wait.
    m.ClearDacWords();
    m.Run(1000);
    CHECK(m.dac_words().size() > 48000, "%d", int(m.dac_words().size()));
    CHECK(m.line(0) == "Forestcaver 2026", "%s", m.screen().c_str());
    CHECK(m.line(1) == version, "%s", m.screen().c_str());
    m.Run(600);
    CHECK(m.line(0) == "CLOCK        1/3", "%s", m.screen().c_str());
    m.Run(800);
    CHECK(m.line(0) == ">tempo       120", "%s", m.screen().c_str());
    CheckHealth(m, "boot screen");
  }
  // A button opens its page at once. The encoder only skips the boot screen.
  for (int i = 0; i < 3; ++i) {
    Module m(chip, hex_file);
    CHECK(m.WaitForText("Forestcaver 2026"), "%s", m.screen().c_str());
    m.Run(100);
    if (i == 0) {
      m.Press(BUTTON_CV_OUT);
    } else if (i == 1) {
      m.Click();
    } else {
      m.Turn(1);
    }
    m.Run(100);
    CHECK(m.line(0) == (i ? "CLOCK        1/3" : "CV           1/3"),
        "%d: %s", i, m.screen().c_str());
    m.Run(800);
    CHECK(m.line(0) == (i ? ">tempo       120" : m.line(0)),
        "%d: %s", i, m.screen().c_str());
    CHECK(m.line(0)[0] == '>', "%d: %s", i, m.screen().c_str());
    CheckHealth(m, "skipped boot screen");
  }
}

static void TestDacWords() {
  Module m(chip, hex_file);
  CHECK(m.WaitForText(">tempo"), "%s", m.screen().c_str());
  m.ClearDacWords();
  m.Run(1000);
  // One audio word for each interrupt (20MHz / 510), and a CV word before one
  // audio word in four.
  const std::vector<DacWord>& words = m.dac_words();
  int num_cv = 0;
  int num_audio = 0;
  int since_cv = -1;
  for (size_t i = 0; i < words.size(); ++i) {
    // Bit 15: channel; bit 13: gain, 0 for 2x; bit 12: output enabled.
    uint8_t command = words[i].value >> 12;
    CHECK(command == 1 || command == 9, "word %04x", words[i].value);
    if (command != 1 && command != 9) {
      break;
    }
    if (words[i].is_cv()) {
      CHECK(since_cv == -1 || since_cv == 4, "%d audio words", since_cv);
      since_cv = 0;
      ++num_cv;
    } else {
      since_cv += since_cv >= 0;
      ++num_audio;
    }
  }
  CHECK(abs(num_audio - 39216) <= 2, "%d", num_audio);
  CHECK(abs(num_cv - 9804) <= 2, "%d", num_cv);
  CheckHealth(m, "DAC words");
}

static void TestButtons() {
  static const char* const titles[6] = {
    "SETUP        2/3", "GATE         1/3", "CV           1/3",
    "AUDIO        1/2", "FREQUENCY    1/4", "PULSE        1/5"
  };
  Module m(chip, hex_file);
  CHECK(m.WaitForText(">tempo"), "%s", m.screen().c_str());
  for (int i = 0; i < 6; ++i) {
    m.Press(static_cast<Button>(i));
    CHECK(m.line(0) == titles[i], "button %d: %s", i, m.screen().c_str());
    CHECK(m.leds() == 1 << i, "button %d: %02x", i, m.leds());
  }
  CheckHealth(m, "buttons");
}

// Whether one click was seen: it starts or stops the editing of a line.
static bool PressWornSwitch(Module* m, int closed_percent, int press_ms) {
  std::string before = m->screen();
  // Bounces all the time while pressed, then for 4ms when released.
  for (int i = 0; i < (press_ms + 4) * 2; ++i) {
    bool released = i >= press_ms * 2;
    m->SetSwitch(rand() % 100 < (released ? 20 : closed_percent));
    m->Run(0.5);
  }
  m->SetSwitch(false);
  m->Run(100);
  return m->screen() != before;
}

static void TestEncoderSwitch() {
  static const int closed_percent[] = { 100, 70, 50, 35 };
  Module m(chip, hex_file);
  CHECK(m.WaitForText(">tempo"), "%s", m.screen().c_str());
  srand(1);
  for (int i = 0; i < 4; ++i) {
    int num_clicks = 0;
    for (int j = 0; j < 30; ++j) {
      m.Run(j * 0.13);
      num_clicks += PressWornSwitch(&m, closed_percent[i], 60);
    }
    printf("  contact closed %d%% of the time: %d/30 clicks\n",
        closed_percent[i], num_clicks);
    // The worst contact can stay open for 10ms, which is a release.
    CHECK(num_clicks >= (closed_percent[i] < 50 ? 28 : 30), "%d%%: %d",
        closed_percent[i], num_clicks);
  }
  // Shorter than the time between two samples: noise.
  std::string before = m.screen();
  for (int i = 0; i < 100; ++i) {
    m.SetSwitch(true);
    m.Run(0.3);
    m.SetSwitch(false);
    m.Run(15.1);
    CHECK(m.screen() == before, "noise: %s", m.screen().c_str());
    before = m.screen();
  }
  CheckHealth(m, "encoder switch");
}

static void TestFixedVoltages() {
  static const char* const levels[] = {
    "-4.95V", "-1.90V", "-0.35V", "0.00V", "+0.40V", "+0.60V",
    "+2.10V", "+3.60V", "+4.35V", "+5.00V"
  };
  static const DacModel dacs[2] = { { 0, 0, 0 }, { 0.013, -14, 19 } };
  for (int i = 0; i < 2; ++i) {
    Module m(chip, hex_file, i ? CalibratedEeprom(dacs[i]) :
        std::vector<uint8_t>());
    CHECK(m.WaitForText(">tempo"), "%s", m.screen().c_str());
    m.Press(BUTTON_CV_OUT);
    CHECK(m.WaitForText(">mode"), "%s", m.screen().c_str());
    CHECK(m.SetLine("mode", "fixed"), "%s", m.screen().c_str());
    for (size_t j = 0; j < sizeof(levels) / sizeof(levels[0]); ++j) {
      CHECK(m.SetLine("level", levels[j]), "%s: %s", levels[j],
          m.screen().c_str());
      double error = m.MeasureCv(dacs[i]) - atof(levels[j]) * 1000;
      printf("  %-10s %s: %+.2fmV\n", i ? "calibrated" : "ideal DAC",
          levels[j], error);
      CHECK(fabs(error) < 1.5, "%s: %.2fmV", levels[j], error);
    }
    CheckHealth(m, "fixed voltages");
  }
}

static void TestCpuTime() {
  static const char* const shapes[] = {
    "saw", "square", "triangle", "sine", "noise"
  };
  Module m(chip, hex_file);
  CHECK(m.WaitForText(">tempo"), "%s", m.screen().c_str());
  WatchBuffers(&m);
  // With the CV of the default settings, a triangle LFO.
  m.Press(BUTTON_AUDIO_OUT);
  CHECK(m.WaitForText(">shape"), "%s", m.screen().c_str());
  for (size_t i = 0; i < sizeof(shapes) / sizeof(shapes[0]); ++i) {
    CHECK(m.SetLine("shape", shapes[i]), "%s", m.screen().c_str());
    int underruns = m.num_underruns();
    m.InterruptLoad();
    m.Run(1500);
    double load = m.InterruptLoad();
    printf("  %-8s: interrupts use %.1f%% of the CPU time, lowest buffer "
        "levels: audio %d/127, CV %d/31\n", shapes[i], load * 100,
        m.TakeLowestLevel(0), m.TakeLowestLevel(1));
    CHECK(m.num_underruns() == underruns, "%s: %d", shapes[i],
        m.num_underruns() - underruns);
    CHECK(load < 0.5, "%s: %.3f", shapes[i], load);
  }
  CheckHealth(m, "CPU time");
}

const Test basic_tests[] = {
  { "startup", TestStartup },
  { "boot screen", TestBootScreen },
  { "DAC words", TestDacWords },
  { "buttons", TestButtons },
  { "encoder switch", TestEncoderSwitch },
  { "fixed voltages", TestFixedVoltages },
  { "CPU time", TestCpuTime },
  { NULL, NULL }
};
