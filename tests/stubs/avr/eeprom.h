// Replacement of <avr/eeprom.h>, to run the tests on a PC: the EEPROM is an
// array, and the pointers are addresses in this array.
#ifndef TESTS_STUBS_AVR_EEPROM_H_
#define TESTS_STUBS_AVR_EEPROM_H_

#include <stddef.h>
#include <stdint.h>
#include <string.h>

extern uint8_t eeprom[2048];

inline bool eeprom_is_ready() { return true; }
inline void eeprom_read_block(void* data, const void* address, size_t size) {
  memcpy(data, eeprom + reinterpret_cast<uintptr_t>(address), size);
}
inline void eeprom_update_byte(uint8_t* address, uint8_t value) {
  eeprom[reinterpret_cast<uintptr_t>(address)] = value;
}

#endif  // TESTS_STUBS_AVR_EEPROM_H_
