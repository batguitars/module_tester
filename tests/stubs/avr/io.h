// Replacement of <avr/io.h>, to run the tests on a PC.
#ifndef TESTS_STUBS_AVR_IO_H_
#define TESTS_STUBS_AVR_IO_H_

#include <stdint.h>

#define _BV(bit) (1 << (bit))

#endif  // TESTS_STUBS_AVR_IO_H_
