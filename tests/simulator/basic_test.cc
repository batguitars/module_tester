// Tests of the complete firmware in the simulator: startup, screen, buttons,
// words sent to the DAC, "fixed" voltages, and CPU time.
//
// basic_test <atmega644 or atmega644p> <.hex file> <addresses of the symbols,
// from avr-nm>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "tests/simulator/module.h"

static int num_errors = 0;

#define CHECK(condition, ...) \
  do { \
    if (!(condition)) { \
      ++num_errors; \
      printf("%s:%d: %s: ", __FILE__, __LINE__, #condition); \
      printf(__VA_ARGS__); \
      printf("\n"); \
    } \
  } while (0)

static std::string chip;
static std::string hex_file;
static std::map<std::string, uint16_t> symbols;

static void LoadSymbols(const char* file_name) {
  FILE* file = fopen(file_name, "r");
  char line[1024];
  while (file && fgets(line, sizeof(line), file)) {
    unsigned address;
    char type;
    char name[1000];
    if (sscanf(line, "%x %c %999s", &address, &type, name) == 3) {
      symbols[name] = address & 0xffff;
    }
  }
  if (file) {
    fclose(file);
  }
}

static uint16_t Symbol(const std::string& name) {
  CHECK(symbols.count(name), "no symbol %s", name.c_str());
  return symbols[name];
}

static void CheckHealth(const Module& m, const char* when) {
  CHECK(m.num_resets() == 0, "%s: %d", when, m.num_resets());
  CHECK(m.num_spi_errors() == 0, "%s: %d", when, m.num_spi_errors());
  CHECK(m.num_missed_interrupts() == 0, "%s: %d", when,
      m.num_missed_interrupts());
}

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

// What the calibration guide saves, for this DAC.
static std::vector<uint8_t> CalibratedEeprom(const DacModel& dac) {
  std::vector<uint8_t> eeprom(2048, 0xff);
  eeprom[448] = 0xdc;
  for (int point = 0; point < 41; ++point) {
    double target = (point - 20) * 250.0;
    int nominal = int(floor(2048 * 8 - target * 8 / 3 + 0.5));
    int best_trim = 0;
    double best_error = 1e9;
    for (int trim = -250; trim <= 250; ++trim) {
      int code_times_8 = nominal - trim;
      double upper = (code_times_8 & 7) / 8.0;
      double error = fabs(dac.Output(code_times_8 >> 3) * (1 - upper) +
          dac.Output((code_times_8 >> 3) + 1) * upper - target);
      if (error < best_error) {
        best_error = error;
        best_trim = trim;
      }
    }
    eeprom[449 + 2 * point] = best_trim & 0xff;
    eeprom[450 + 2 * point] = (best_trim >> 8) & 0xff;
  }
  return eeprom;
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
  std::string prefix = "_ZN6avrlib10RingBufferIN13module_tester";
  m.WatchBuffer(Symbol(prefix + "16AudioBufferSpecsEE9read_ptr_E"),
      Symbol(prefix + "16AudioBufferSpecsEE10write_ptr_E"), 128, 1);
  m.WatchBuffer(Symbol(prefix + "13CvBufferSpecsEE9read_ptr_E"),
      Symbol(prefix + "13CvBufferSpecsEE10write_ptr_E"), 32, 4);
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

int main(int argc, char** argv) {
  if (argc != 4) {
    printf("usage: %s chip hex_file symbols\n", argv[0]);
    return 1;
  }
  setvbuf(stdout, NULL, _IOLBF, 0);
  chip = argv[1];
  hex_file = argv[2];
  LoadSymbols(argv[3]);
  static const struct {
    const char* name;
    void (*run)();
  } tests[] = {
    { "startup", TestStartup },
    { "DAC words", TestDacWords },
    { "buttons", TestButtons },
    { "encoder switch", TestEncoderSwitch },
    { "fixed voltages", TestFixedVoltages },
    { "CPU time", TestCpuTime },
  };
  for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
    printf("%s: %s\n", chip.c_str(), tests[i].name);
    tests[i].run();
  }
  if (num_errors) {
    printf("%s: %d errors\n", chip.c_str(), num_errors);
    return 1;
  }
  printf("%s: all tests passed\n", chip.c_str());
  return 0;
}
