// Included before everything else when building for the ATmega644 (CHIP=644).
//
// avrlib only knows the ATmega644P; the ATmega644 is the same, without the
// second serial port.

#ifndef MODULE_TESTER_ATMEGA644_H_
#define MODULE_TESTER_ATMEGA644_H_

#include "avrlib/gpio.h"

#undef HAS_USART1

#endif  // MODULE_TESTER_ATMEGA644_H_
