// Runs the tests of the complete firmware in the simulator.
//
// simulator_test <atmega644 or atmega644p> <.hex file> <addresses of the
// symbols, from avr-nm> <.hex file of the bootloader> <.syx file>
//     [start of the names of the tests to run]

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <map>

#include "tests/simulator/test.h"

int num_errors = 0;
std::string chip;
std::string hex_file;
std::string bootloader_file;
std::string syx_file;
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

uint16_t Symbol(const std::string& name) {
  CHECK(symbols.count(name), "no symbol %s", name.c_str());
  return symbols[name];
}

void Set(Module* m, const std::string& title, const std::string& name,
         const std::string& value) {
  GoTo(m, title);
  CHECK(m->SetLine(name, value), "%s %s %s: %s", title.c_str(), name.c_str(),
      value.c_str(), m->screen().c_str());
}

void SendMessage(Module* m, const std::string& bytes) {
  for (size_t i = 0; i < bytes.size(); i += 3) {
    m->SendMidi(strtol(bytes.c_str() + i, NULL, 16));
  }
}

void WatchBuffers(Module* m, bool cv) {
  std::string prefix = "_ZN13module_tester12SampleBufferINS_";
  m->WatchBuffer(Symbol(prefix + "16AudioBufferSpecsEE9read_ptr_E"),
      Symbol(prefix + "16AudioBufferSpecsEE10write_ptr_E"), 128, 1);
  if (!cv) {
    return;
  }
  m->WatchBuffer(Symbol(prefix + "13CvBufferSpecsEE9read_ptr_E"),
      Symbol(prefix + "13CvBufferSpecsEE10write_ptr_E"), 32, 4);
}

void CheckHealth(const Module& m, const char* when) {
  CHECK(m.num_resets() == 0, "%s: %d", when, m.num_resets());
  CHECK(m.num_spi_errors() == 0, "%s: %d", when, m.num_spi_errors());
  CHECK(m.num_eeprom_errors() == 0, "%s: %d", when, m.num_eeprom_errors());
  CHECK(m.num_missed_interrupts() == 0, "%s: %d", when,
      m.num_missed_interrupts());
  CHECK(m.num_underruns() == 0, "%s: %d", when, m.num_underruns());
  // The exact timing changes with each version: not too close to a gap.
  CHECK(m.smallest_margin() >= 10, "%s: buffers at %d%%", when,
      m.smallest_margin());
}

std::vector<uint8_t> CalibratedEeprom(const DacModel& dac) {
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

static void RunTests(const Test* tests, const char* filter) {
  for (; tests->name; ++tests) {
    if (!strncmp(tests->name, filter, strlen(filter))) {
      printf("%s: %s\n", chip.c_str(), tests->name);
      tests->run();
    }
  }
}

int main(int argc, char** argv) {
  if (argc != 6 && argc != 7) {
    printf("usage: %s chip hex_file symbols bootloader syx_file [test]\n", argv[0]);
    return 1;
  }
  setvbuf(stdout, NULL, _IOLBF, 0);
  chip = argv[1];
  hex_file = argv[2];
  LoadSymbols(argv[3]);
  bootloader_file = argv[4];
  syx_file = argv[5];
  const char* filter = argc == 7 ? argv[6] : "";
  RunTests(basic_tests, filter);
  RunTests(interface_tests, filter);
  RunTests(signal_tests, filter);
  RunTests(measurement_tests, filter);
  RunTests(saved_data_tests, filter);
  RunTests(bootloader_tests, filter);
  if (num_errors) {
    printf("%s: %d errors\n", chip.c_str(), num_errors);
    return 1;
  }
  printf("%s: all tests passed\n", chip.c_str());
  return 0;
}
