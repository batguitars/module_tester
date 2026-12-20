// Replacement of the AVR assembly of avrlib/op.h, to run the tests on a PC.
// Only has the functions which are used by the signal generator.
#ifndef TESTS_STUBS_AVRLIB_OP_H_
#define TESTS_STUBS_AVRLIB_OP_H_

#include <avr/pgmspace.h>
#include <stdint.h>

namespace avrlib {

static inline uint8_t U8AddClip(uint8_t value, uint8_t increment, uint8_t max) {
  value += increment;
  return value > max ? max : value;
}
static inline uint8_t U8Swap4(uint8_t a) {
  return (a << 4) | (a >> 4);
}
static inline uint16_t U8U8Mul(uint8_t a, uint8_t b) {
  return a * b;
}
static inline uint8_t U8U8MulShift8(uint8_t a, uint8_t b) {
  return a * b >> 8;
}
static inline uint16_t U16U8MulShift8(uint16_t a, uint8_t b) {
  return (static_cast<uint32_t>(a) * b) >> 8;
}

static inline int16_t S16U8MulShift8(int16_t a, uint8_t b) {
  return (static_cast<int32_t>(a) * b) >> 8;
}
static inline int16_t S16U16MulShift16(int16_t a, uint16_t b) {
  return (static_cast<int64_t>(a) * b) >> 16;
}
static inline uint16_t U16U16MulShift16(uint16_t a, uint16_t b) {
  return (static_cast<uint32_t>(a) * b) >> 16;
}
static inline uint8_t InterpolateSample(
    const prog_uint8_t* table, uint16_t phase) {
  uint8_t a = pgm_read_byte(table + (phase >> 8));
  uint8_t b = pgm_read_byte(table + (phase >> 8) + 1);
  uint8_t balance = phase & 0xff;
  return (a * (255 - balance) + b * balance) >> 8;
}

}  // namespace avrlib

#endif  // TESTS_STUBS_AVRLIB_OP_H_
