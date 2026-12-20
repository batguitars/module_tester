// Copyright 2013 Emilie Gillet.
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.
//
// -----------------------------------------------------------------------------
//
// Inner loops of the audio output. With 39000 samples per second, they take a
// large part of the CPU time, so they are written in assembly. They are 1.5 to 2.5
// times as fast as what the compiler does with the C++ version below, which gives
// the same samples and is compiled on a PC.
//
// The samples are rendered in groups of 4, with the same amplitude. It must be
// stored in the place of the first sample of each group: there are not enough
// registers for the address of another table.

#ifndef MODULE_TESTER_AUDIO_LOOPS_H_
#define MODULE_TESTER_AUDIO_LOOPS_H_

#include <avr/pgmspace.h>

#include "avrlib/base.h"
#include "avrlib/op.h"

namespace module_tester {

// Multiplier and increment of the random generator.
static const uint32_t kNoiseMultiplier = 1664525L;  // 0x19660d
static const uint32_t kNoiseIncrement = 1013904223L;

#ifdef __AVR__

// z, t: temporary registers; z is 0.
// Multiplies the signed r by the unsigned amplitude, adds 2048 to the upper 16
// bits, and stores them at X.
#define SCALE_AND_STORE(r, amplitude) \
    "mul %A[" r "], %A[" amplitude "]"    "\n\t" \
    "mov %[t], r1"                        "\n\t" \
    "mulsu %B[" r "], %B[" amplitude "]"  "\n\t" \
    "movw r30, r0"                        "\n\t" \
    "mul %B[" amplitude "], %A[" r "]"    "\n\t" \
    "add %[t], r0"                        "\n\t" \
    "adc r30, r1"                         "\n\t" \
    "adc r31, %[z]"                       "\n\t" \
    "mulsu %B[" r "], %A[" amplitude "]"  "\n\t" \
    "sbc r31, %[z]"                       "\n\t" \
    "add %[t], r0"                        "\n\t" \
    "adc r30, r1"                         "\n\t" \
    "adc r31, %[z]"                       "\n\t" \
    "subi r31, 0xf8"                      "\n\t" \
    "st X+, r30"                          "\n\t" \
    "st X+, r31"                          "\n\t"

// Repeated for each group, and for each of its 4 samples.
#define BEGIN_GROUPS \
    "1:"                                  "\n\t" \
    "ld %A[amplitude], X+"                "\n\t" \
    "ld %B[amplitude], X"                 "\n\t" \
    "sbiw r26, 1"                         "\n\t" \
    ".rept 4"                             "\n\t"
#define END_GROUPS \
    ".endr"                               "\n\t" \
    "dec %[num_groups]"                   "\n\t" \
    "breq 2f"                             "\n\t" \
    "rjmp 1b"                             "\n\t" \
    "2:"                                  "\n\t"

// Adds the increment to the phase.
#define UPDATE_PHASE \
    "add %A[phase], %A[increment]"        "\n\t" \
    "adc %B[phase], %B[increment]"        "\n\t" \
    "adc %C[phase], %C[increment]"        "\n\t" \
    "adc %D[phase], %D[increment]"        "\n\t"

// Sample of a wave of 257 bytes, in r31. The same as avrlib::InterpolateSample.
#define INTERPOLATE(wave) \
    "movw r30, %A[" wave "]"              "\n\t" \
    "add r30, %D[phase]"                  "\n\t" \
    "adc r31, %[z]"                       "\n\t" \
    "lpm %[t], Z+"                        "\n\t" \
    "lpm r0, Z"                           "\n\t" \
    "mul r0, %C[phase]"                   "\n\t" \
    "movw r30, r0"                        "\n\t" \
    "com %C[phase]"                       "\n\t" \
    "mul %[t], %C[phase]"                 "\n\t" \
    "add r30, r0"                         "\n\t" \
    "adc r31, r1"                         "\n\t" \
    "com %C[phase]"                       "\n\t"

// Mix of two waves.
static inline void RenderWaves(
    uint16_t* out, uint32_t* phase_ptr, uint32_t increment,
    const prog_uint8_t* wave_1, const prog_uint8_t* wave_2,
    uint8_t gain_1, uint8_t gain_2, uint8_t num_groups) {
  uint32_t phase = *phase_ptr;
  uint16_t sample;
  uint16_t amplitude;
  uint8_t t;
  uint8_t z;
  asm volatile(
    "clr %[z]"                            "\n\t"
    BEGIN_GROUPS
    UPDATE_PHASE
    INTERPOLATE("wave_1")
    "mul r31, %[gain_1]"                  "\n\t"
    "movw %A[sample], r0"                 "\n\t"
    INTERPOLATE("wave_2")
    "mul r31, %[gain_2]"                  "\n\t"
    "add %A[sample], r0"                  "\n\t"
    "adc %B[sample], r1"                  "\n\t"
    "subi %B[sample], 0x80"               "\n\t"
    SCALE_AND_STORE("sample", "amplitude")
    END_GROUPS
    "clr r1"                              "\n\t"
    : [phase] "+r" (phase), [out] "+x" (out), [sample] "=&a" (sample),
      [t] "=&r" (t), [z] "=&r" (z),
      [amplitude] "=&a" (amplitude), [num_groups] "+r" (num_groups)
    : [increment] "r" (increment), [wave_1] "r" (wave_1),
      [wave_2] "r" (wave_2), [gain_1] "r" (gain_1), [gain_2] "r" (gain_2)
    : "r30", "r31", "memory"
  );
  *phase_ptr = phase;
}

// Wave of 257 words.
static inline void RenderSine(
    uint16_t* out, uint32_t* phase_ptr, uint32_t increment,
    const prog_uint16_t* wave, uint8_t num_groups) {
  uint32_t phase = *phase_ptr;
  uint16_t sample;
  uint16_t delta;
  uint8_t fractional;
  uint16_t amplitude;
  uint8_t t;
  uint8_t z;
  asm volatile(
    "clr %[z]"                            "\n\t"
    BEGIN_GROUPS
    UPDATE_PHASE
    "movw r30, %A[wave]"                  "\n\t"
    "add r30, %D[phase]"                  "\n\t"
    "adc r31, %[z]"                       "\n\t"
    "add r30, %D[phase]"                  "\n\t"
    "adc r31, %[z]"                       "\n\t"
    "lpm %A[sample], Z+"                  "\n\t"
    "lpm %B[sample], Z+"                  "\n\t"
    "lpm %A[delta], Z+"                   "\n\t"
    "lpm %B[delta], Z"                    "\n\t"
    "sub %A[delta], %A[sample]"           "\n\t"
    "sbc %B[delta], %B[sample]"           "\n\t"
    // Adds (delta * fractional part of the phase) >> 8.
    "mov %[fractional], %C[phase]"        "\n\t"
    "mul %A[delta], %[fractional]"        "\n\t"
    "mov %[t], r1"                        "\n\t"
    "mulsu %B[delta], %[fractional]"      "\n\t"
    "add %[t], r0"                        "\n\t"
    "adc r1, %[z]"                        "\n\t"
    "add %A[sample], %[t]"                "\n\t"
    "adc %B[sample], r1"                  "\n\t"
    "subi %B[sample], 0x80"               "\n\t"
    SCALE_AND_STORE("sample", "amplitude")
    END_GROUPS
    "clr r1"                              "\n\t"
    : [phase] "+r" (phase), [out] "+x" (out), [sample] "=&a" (sample),
      [delta] "=&a" (delta), [fractional] "=&a" (fractional),
      [t] "=&r" (t), [z] "=&r" (z),
      [amplitude] "=&a" (amplitude), [num_groups] "+r" (num_groups)
    : [increment] "r" (increment), [wave] "r" (wave)
    : "r30", "r31", "memory"
  );
  *phase_ptr = phase;
}

static inline void RenderNoise(
    uint16_t* out, uint32_t* state_ptr, uint8_t num_groups) {
  uint32_t state = *state_ptr;
  uint32_t product;
  uint16_t amplitude;
  uint8_t t;
  uint8_t z;
  asm volatile(
    "clr %[z]"                            "\n\t"
    BEGIN_GROUPS
    // The lower 32 bits of the product.
    "mul %A[state], %[m0]"                "\n\t"
    "movw %A[product], r0"                "\n\t"
    "mul %C[state], %[m0]"                "\n\t"
    "movw %C[product], r0"                "\n\t"
    "mul %B[state], %[m0]"                "\n\t"
    "add %B[product], r0"                 "\n\t"
    "adc %C[product], r1"                 "\n\t"
    "adc %D[product], %[z]"               "\n\t"
    "mul %D[state], %[m0]"                "\n\t"
    "add %D[product], r0"                 "\n\t"
    "mul %A[state], %[m1]"                "\n\t"
    "add %B[product], r0"                 "\n\t"
    "adc %C[product], r1"                 "\n\t"
    "adc %D[product], %[z]"               "\n\t"
    "mul %B[state], %[m1]"                "\n\t"
    "add %C[product], r0"                 "\n\t"
    "adc %D[product], r1"                 "\n\t"
    "mul %C[state], %[m1]"                "\n\t"
    "add %D[product], r0"                 "\n\t"
    "mul %A[state], %[m2]"                "\n\t"
    "add %C[product], r0"                 "\n\t"
    "adc %D[product], r1"                 "\n\t"
    "mul %B[state], %[m2]"                "\n\t"
    "add %D[product], r0"                 "\n\t"
    "movw %A[state], %A[product]"         "\n\t"
    "movw %C[state], %C[product]"         "\n\t"
    "subi %A[state], lo8(-(%[c]))"        "\n\t"
    "sbci %B[state], hi8(-(%[c]))"        "\n\t"
    "sbci %C[state], hlo8(-(%[c]))"       "\n\t"
    "sbci %D[state], hhi8(-(%[c]))"       "\n\t"
    SCALE_AND_STORE("state", "amplitude")
    END_GROUPS
    "clr r1"                              "\n\t"
    : [state] "+a" (state), [out] "+x" (out), [product] "=&r" (product),
      [t] "=&r" (t), [z] "=&r" (z),
      [amplitude] "=&a" (amplitude), [num_groups] "+r" (num_groups)
    : [m0] "r" (static_cast<uint8_t>(kNoiseMultiplier)),
      [m1] "r" (static_cast<uint8_t>(kNoiseMultiplier >> 8)),
      [m2] "r" (static_cast<uint8_t>(kNoiseMultiplier >> 16)),
      [c] "i" (kNoiseIncrement)
    : "r30", "r31", "memory"
  );
  *state_ptr = state;
}

#undef BEGIN_GROUPS
#undef END_GROUPS
#undef SCALE_AND_STORE
#undef UPDATE_PHASE
#undef INTERPOLATE

#else  // __AVR__

static inline void RenderWaves(
    uint16_t* out, uint32_t* phase, uint32_t increment,
    const prog_uint8_t* wave_1, const prog_uint8_t* wave_2,
    uint8_t gain_1, uint8_t gain_2, uint8_t num_groups) {
  uint16_t amplitude = 0;
  for (uint8_t i = 0; i < 4 * num_groups; ++i) {
    amplitude = i & 3 ? amplitude : *out;
    *phase += increment;
    uint16_t position = *phase >> 16;
    uint16_t sample = avrlib::U8U8Mul(
        avrlib::InterpolateSample(wave_1, position), gain_1);
    sample += avrlib::U8U8Mul(
        avrlib::InterpolateSample(wave_2, position), gain_2);
    *out++ = 2048 + avrlib::S16U16MulShift16(sample + 32768, amplitude);
  }
}

static inline void RenderSine(
    uint16_t* out, uint32_t* phase, uint32_t increment,
    const prog_uint16_t* wave, uint8_t num_groups) {
  uint16_t amplitude = 0;
  for (uint8_t i = 0; i < 4 * num_groups; ++i) {
    amplitude = i & 3 ? amplitude : *out;
    *phase += increment;
    uint8_t index = *phase >> 24;
    uint16_t a = pgm_read_word(wave + index);
    uint16_t b = pgm_read_word(wave + index + 1);
    uint16_t sample = a + avrlib::S16U8MulShift8(b - a, *phase >> 16);
    *out++ = 2048 + avrlib::S16U16MulShift16(sample + 32768, amplitude);
  }
}

static inline void RenderNoise(
    uint16_t* out, uint32_t* state, uint8_t num_groups) {
  uint16_t amplitude = 0;
  for (uint8_t i = 0; i < 4 * num_groups; ++i) {
    amplitude = i & 3 ? amplitude : *out;
    *state = *state * kNoiseMultiplier + kNoiseIncrement;
    *out++ = 2048 + avrlib::S16U16MulShift16(*state, amplitude);
  }
}

#endif  // __AVR__

}  // namespace module_tester

#endif  // MODULE_TESTER_AUDIO_LOOPS_H_
