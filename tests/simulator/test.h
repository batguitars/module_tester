// Common to all the tests in the simulator.

#ifndef TESTS_SIMULATOR_TEST_H_
#define TESTS_SIMULATOR_TEST_H_

#include <stdint.h>
#include <stdio.h>

#include <string>
#include <vector>

#include "tests/simulator/module.h"

#define CHECK(condition, ...) \
  do { \
    if (!(condition)) { \
      ++num_errors; \
      printf("%s:%d: %s: ", __FILE__, __LINE__, #condition); \
      printf(__VA_ARGS__); \
      printf("\n"); \
    } \
  } while (0)

struct Test {
  const char* name;
  void (*run)();
};

// Both end with a NULL name.
extern const Test basic_tests[];
extern const Test saved_data_tests[];
extern const Test bootloader_tests[];
extern const Test interface_tests[];
extern const Test signal_tests[];
extern const Test measurement_tests[];

extern int num_errors;
extern std::string chip;
extern std::string hex_file;
extern std::string bootloader_file;
extern std::string syx_file;

// Address of a variable in RAM.
uint16_t Symbol(const std::string& name);

// Waits for the first page.
void Start(Module* m);
// Selects the sub-page which has this title.
void GoTo(Module* m, const std::string& title);
// Selects a sub-page, and sets one of its lines.
void Set(Module* m, const std::string& title, const std::string& name,
         const std::string& value);
// Sends a MIDI message, for example "90 3c 64".
void SendMessage(Module* m, const std::string& bytes);
// From now on, CheckHealth() also checks that the buffers were never empty.
void WatchBuffers(Module* m, bool cv = true);

// No restart, and no error which the module would not show.
void CheckHealth(const Module& m, const char* when);

// What the calibration guide saves, for this DAC.
std::vector<uint8_t> CalibratedEeprom(const DacModel& dac);

#endif  // TESTS_SIMULATOR_TEST_H_
