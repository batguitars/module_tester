// Replacement of avrlib/gpio.h, to run the tests on a PC: the pins do nothing.
#ifndef TESTS_STUBS_AVRLIB_GPIO_H_
#define TESTS_STUBS_AVRLIB_GPIO_H_

#include <stdint.h>

namespace avrlib {

enum PinMode { DIGITAL_INPUT, DIGITAL_OUTPUT };
struct PortD { };

template<typename Port, uint8_t pin>
struct Gpio {
  static void set_mode(uint8_t) { }
  static void High() { }
  static void Low() { }
};

}  // namespace avrlib

#endif  // TESTS_STUBS_AVRLIB_GPIO_H_
