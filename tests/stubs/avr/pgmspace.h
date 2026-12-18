// Replacement of <avr/pgmspace.h>, to run the tests on a PC.
#ifndef TESTS_STUBS_AVR_PGMSPACE_H_
#define TESTS_STUBS_AVR_PGMSPACE_H_

#include <stdint.h>
#include <string.h>

#define PROGMEM
#define PSTR(s) (s)
typedef char prog_char;
typedef int8_t prog_int8_t;
typedef uint8_t prog_uint8_t;
typedef int16_t prog_int16_t;
typedef uint16_t prog_uint16_t;
typedef int32_t prog_int32_t;
typedef uint32_t prog_uint32_t;

template<typename T> inline T ReadProgmem(const T* p) { return *p; }
#define pgm_read_byte(p) ReadProgmem(p)
#define pgm_read_word(p) ReadProgmem(p)
#define pgm_read_dword(p) ReadProgmem(p)
#define memcpy_P memcpy
#define strncpy_P strncpy

#endif  // TESTS_STUBS_AVR_PGMSPACE_H_
