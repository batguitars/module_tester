// Copyright 2013 Emilie Gillet..
//
// Author: Emilie Gillet (emilie.o.gillet@gmail.com)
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

#include <util/atomic.h>

#include "avrlib/boot.h"
#include "avrlib/gpio.h"
#include "avrlib/parallel_io.h"
#include "avrlib/timer.h"
#include "avrlib/watchdog_timer.h"

#include "midi/midi.h"

#include "module_tester/cable_tester.h"
#include "module_tester/frequency_counter.h"
#include "module_tester/hardware_config.h"
#include "module_tester/midi_dispatcher.h"
#include "module_tester/midi_monitor.h"
#include "module_tester/pulse_counter.h"
#include "module_tester/settings_storage.h"
#include "module_tester/signal_generator.h"
#include "module_tester/ui.h"
#include "module_tester/vco_tuner.h"

using namespace avrlib;
using namespace module_tester;
using namespace midi;

MidiIO midi_io;
MidiBuffer midi_in_buffer;
MidiStreamParser<MidiDispatcher> midi_parser;

SystemTimer sys_timer;
AudioTimer audio_timer;
TuningTimer tuning_timer;

ClockOutput clock_output;
GateOutput gate_output;
GateInput gate_input;

DacInterface dac_interface;

volatile uint8_t midi_clock_ticks = 0;

inline void PollMidiIn() {
  if (midi_io.readable()) {
    uint8_t byte = midi_io.ImmediateRead();
    if (byte == 0xf8) {
      midi_monitor.OnClock();
      // Also modified by the DAC interrupt.
      if (signal_generator.data().clock.midi_mode) {
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
          ++midi_clock_ticks;
        }
      }
    } else {
      if (byte == 0xfa) {
        // MIDI start: the next clock is on the beat, and sends a pulse.
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
          uint8_t prescaler = signal_generator.clock_prescaler();
          midi_clock_ticks = prescaler ? prescaler - 1 : 0;
          signal_generator.RestartMidiClock();
        }
      }
      midi_in_buffer.NonBlockingWrite(byte);
    }
  }
}

// 4.9kHz: MIDI in/out; gate & clock poll.
// 1.22kHz: UI poll
ISR(TIMER0_OVF_vect, ISR_NOBLOCK) {
  static uint8_t cycle = 0;
  PollMidiIn();
  if ((cycle & 0x1) == 0) {
    ui.Poll();
  }
  if ((cycle & 0x3) == 0) {
    TickSystemClock();
  }
  ++cycle;
}

// 2.5 MHz timebase used for time measurements
volatile uint8_t num_overflows;

// Protection against audio input signals with more edges than can be
// processed. An overloaded input is ignored, except for one timer period
// (3.3ms) from time to time, to check if the signal is still too high.
// The limit depends on the CPU time used by the audio output.
static const uint8_t kOverloadEdges = 46;  // 14kHz.
static const uint8_t kOverloadEdgesNoise = 33;  // 10kHz.
static const uint8_t kOverloadHysteresis = 6;  // 2kHz.
static const uint8_t kOverloadRetry = 30;  // 100ms.
static volatile uint8_t max_edges = kOverloadEdges;
static uint8_t num_edges;
static uint8_t overload_timer;

static inline void SetInputCapture(bool enabled) {
  if (enabled) {
    TIFR1 = _BV(ICF1);
    TIMSK1 |= _BV(ICIE1);
  } else {
    TIMSK1 &= ~_BV(ICIE1);
  }
}

static uint16_t previous_time;

// Complete handling of an edge on the audio input. Called by the interrupt below,
// which saves fewer registers.
extern "C" void __vector_capture_slow() __attribute__((signal, used));
void __vector_capture_slow() {
  uint16_t current_time = ICR1;
  uint8_t overflows = num_overflows;
  if ((TIFR1 & _BV(TOV1)) && !(current_time & 0x8000)) {
    // The timer overflowed before the capture, but the overflow interrupt has
    // not been serviced yet.
    ++overflows;
    TIFR1 = _BV(TOV1);
  }
  uint32_t interval = current_time + \
      (static_cast<uint32_t>(overflows) << 16) - previous_time;
  previous_time = current_time;
  num_overflows = 0;
  if (frequency_counter.overloaded()) {
    // Only count the edges.
    if (++num_edges >= max_edges - kOverloadHysteresis) {
      SetInputCapture(false);
    }
    return;
  }
  if (overflows) {
    num_edges = 0;
  } else if (++num_edges >= max_edges) {
    SetInputCapture(false);
    overload_timer = 0;
    frequency_counter.set_overloaded(true);
    return;
  }
  frequency_counter.UpdateFrequencyMeasurement(interval);
  // The VCO tuner and the cable tester are never used at the same time.
  if (frequency_counter.track_spread()) {
    frequency_counter.TrackSpread(interval);
  } else {
    cable_tester.OnAudioEdge(interval);
  }
}

// Most edges only add an interval to the measurement: this takes less than half
// of the time, which is needed for a 14kHz signal with the slowest settings. The
// other cases jump to the complete version above, before anything is changed:
// an overflow of the timer (pending, or since the last edge), an overloaded
// input, too many edges, the VCO tuner (track_spread_) and the cable test.
ISR(TIMER1_CAPT_vect, ISR_NAKED) {
  asm volatile(
    "push r24"                        "\n\t"
    "in r24, __SREG__"                "\n\t"
    "push r24"                        "\n\t"
    "push r25"                        "\n\t"
    "push r26"                        "\n\t"
    "push r27"                        "\n\t"
    "sbic %[tifr], %[tov]"            "\n\t"
    "rjmp 9f"                         "\n\t"
    "lds r24, %[overflows]"           "\n\t"
    "lds r25, %[overloaded]"          "\n\t"
    "or r24, r25"                     "\n\t"
    "lds r25, %[spread]"              "\n\t"
    "or r24, r25"                     "\n\t"
    "lds r25, %[cable]"               "\n\t"
    "or r24, r25"                     "\n\t"
    "breq 2f"                         "\n\t"
    "rjmp 9f"                         "\n\t"
    "2:"                              "\n\t"
    "lds r24, %[edges]"               "\n\t"
    "inc r24"                         "\n\t"
    "lds r25, %[max_edges]"           "\n\t"
    "cp r24, r25"                     "\n\t"
    "brlo 3f"                         "\n\t"
    "rjmp 9f"                         "\n\t"
    "3:"                              "\n\t"
    // Nothing is changed before this.
    "sts %[edges], r24"               "\n\t"
    // interval = ICR1 - previous_time. The low byte must be read first.
    "lds r26, %[icr]"                 "\n\t"
    "lds r27, %[icr]+1"               "\n\t"
    "lds r24, %[previous]"            "\n\t"
    "lds r25, %[previous]+1"          "\n\t"
    "sts %[previous], r26"            "\n\t"
    "sts %[previous]+1, r27"          "\n\t"
    "sub r26, r24"                    "\n\t"
    "sbc r27, r25"                    "\n\t"
    // interval_ += interval. clr does not change the carry.
    "lds r24, %[interval]"            "\n\t"
    "add r24, r26"                    "\n\t"
    "sts %[interval], r24"            "\n\t"
    "lds r24, %[interval]+1"          "\n\t"
    "adc r24, r27"                    "\n\t"
    "sts %[interval]+1, r24"          "\n\t"
    "clr r27"                         "\n\t"
    "lds r24, %[interval]+2"          "\n\t"
    "lds r25, %[interval]+3"          "\n\t"
    "adc r24, r27"                    "\n\t"
    "adc r25, r27"                    "\n\t"
    "sts %[interval]+2, r24"          "\n\t"
    "sts %[interval]+3, r25"          "\n\t"
    // ++num_measurements_.
    "lds r26, %[num]"                 "\n\t"
    "lds r27, %[num]+1"               "\n\t"
    "adiw r26, 1"                     "\n\t"
    "sts %[num], r26"                 "\n\t"
    "sts %[num]+1, r27"               "\n\t"
    // A measurement lasts 0.1s or more: (F_CPU / 10) >> 16 is 30.
    "sbiw r24, 30"                    "\n\t"
    "brlo 1f"                         "\n\t"
    "sts %[current_num], r26"         "\n\t"
    "sts %[current_num]+1, r27"       "\n\t"
    "lds r24, %[interval]"            "\n\t"
    "sts %[current_interval], r24"    "\n\t"
    "lds r24, %[interval]+1"          "\n\t"
    "sts %[current_interval]+1, r24"  "\n\t"
    "lds r24, %[interval]+2"          "\n\t"
    "sts %[current_interval]+2, r24"  "\n\t"
    "lds r24, %[interval]+3"          "\n\t"
    "sts %[current_interval]+3, r24"  "\n\t"
    "clr r24"                         "\n\t"
    "sts %[interval], r24"            "\n\t"
    "sts %[interval]+1, r24"          "\n\t"
    "sts %[interval]+2, r24"          "\n\t"
    "sts %[interval]+3, r24"          "\n\t"
    "sts %[num], r24"                 "\n\t"
    "sts %[num]+1, r24"               "\n\t"
    "1:"                              "\n\t"
    "pop r27"                         "\n\t"
    "pop r26"                         "\n\t"
    "pop r25"                         "\n\t"
    "pop r24"                         "\n\t"
    "out __SREG__, r24"               "\n\t"
    "pop r24"                         "\n\t"
    "reti"                            "\n\t"
    "9:"                              "\n\t"
    "pop r27"                         "\n\t"
    "pop r26"                         "\n\t"
    "pop r25"                         "\n\t"
    "pop r24"                         "\n\t"
    "out __SREG__, r24"               "\n\t"
    "pop r24"                         "\n\t"
    "jmp __vector_capture_slow"       "\n\t"
    :
    : [tifr] "I" (_SFR_IO_ADDR(TIFR1)), [tov] "I" (TOV1),
      [icr] "i" (&ICR1), [overflows] "i" (&num_overflows),
      [overloaded] "i" (&FrequencyCounter::overloaded_),
      [spread] "i" (&FrequencyCounter::track_spread_),
      [cable] "i" (&CableTester::running_),
      [edges] "i" (&num_edges), [max_edges] "i" (&max_edges),
      [previous] "i" (&previous_time),
      [interval] "i" (&FrequencyCounter::interval_),
      [num] "i" (&FrequencyCounter::num_measurements_),
      [current_interval] "i" (&FrequencyCounter::current_interval_),
      [current_num] "i" (&FrequencyCounter::current_num_measurements_));
}

ISR(TIMER1_OVF_vect) {
  ++num_overflows;
  if (frequency_counter.overloaded()) {
    ++overload_timer;
    if (overload_timer == kOverloadRetry) {
      num_edges = 0;
      SetInputCapture(true);
    } else if (overload_timer > kOverloadRetry) {
      overload_timer = 0;
      num_edges = 0;
      // Still enabled: there were not too many edges during this period.
      if (TIMSK1 & _BV(ICIE1)) {
        frequency_counter.set_overloaded(false);
      }
    }
  }
}

static uint32_t pulse_duration;
static LongWord pulse_period;
static uint8_t counter;
static uint8_t gate_state;
static uint8_t gate_output_state;

// Kept out of the DAC interrupt so that it has fewer registers to save.
static void __attribute__((noinline)) OnGateInputRise() {
  pulse_counter.UpdatePulseMeasurement(pulse_duration, pulse_period.value);
  pulse_counter.StopLatencyMeasurement();
  cable_tester.OnGateEdge(pulse_period.value);
  signal_generator.Trigger();
}

// 39kHz audio output clock
ISR(TIMER2_OVF_vect) {
  Word sample_12bits;
  
  dac_interface.Strobe();
  if (!(counter & 0x3)) {
    Word cv_sample;
    cv_sample.value = signal_generator.ReadCvSample();
    sample_12bits.value = (cv_sample.value & 0x0fff) | 0x9000;
    dac_interface.Overwrite(sample_12bits.bytes[1]);
    if (signal_generator.data().clock.midi_mode &&
        !signal_generator.test_mode()) {
      uint8_t prescaler = signal_generator.clock_prescaler();
      if (midi_clock_ticks >= prescaler) {
        midi_clock_ticks -= prescaler;
        signal_generator.MidiClockPulse();
      }
      if (signal_generator.DecreaseClockPulse()) {
        cv_sample.bytes[1] |= 0x80;
      }
    }
    clock_output.set_value(cv_sample.bytes[1] & 0x80);
    uint8_t new_gate_output = cv_sample.bytes[1] & 0x40;
    gate_output.set_value(new_gate_output);
    if (new_gate_output && !gate_output_state) {
      pulse_counter.StartLatencyMeasurement();
    }
    gate_output_state = new_gate_output;
    dac_interface.Wait();
    dac_interface.Send(sample_12bits.bytes[0]);
    dac_interface.Strobe();
  }
  
  // Masked, since the upper bits select the gain and the channel of the DAC.
  sample_12bits.value = (signal_generator.ReadAudioSample() & 0x0fff) | 0x1000;
  dac_interface.Overwrite(sample_12bits.bytes[1]);
  uint8_t new_gate_state = !gate_input.value();
  ui.set_gate(new_gate_state);
  if (gate_state && !new_gate_state) {
    pulse_duration = pulse_period.value;
  }
  bool gate_rise = new_gate_state && !gate_state;
  gate_state = new_gate_state;
  signal_generator.set_gate_state(new_gate_state);
  dac_interface.Wait();
  dac_interface.Overwrite(sample_12bits.bytes[0]);
  if (gate_rise) {
    OnGateInputRise();
    pulse_period.value = 0;
  }
  pulse_counter.TickLatencyMeasurement();
  // 32-bit increment, usually limited to the low word.
  if (++pulse_period.words[0] == 0) {
    ++pulse_period.words[1];
  }
  ++counter;
  dac_interface.Wait();
}

inline void Init() {
  sei();
  UCSR0B = 0;
  ResetWatchdog();
  
  midi_io.Init();
  
  dac_interface.Init();
  
  signal_generator.Init();
  frequency_counter.Init();
  pulse_counter.Init();
  settings_storage.Load();
  ui.Init();
  
  sys_timer.set_prescaler(2);
  sys_timer.set_mode(TIMER_PWM_PHASE_CORRECT);
  sys_timer.Start();
  
  clock_output.set_mode(DIGITAL_OUTPUT);
  gate_output.set_mode(DIGITAL_OUTPUT);
  gate_input.set_mode(DIGITAL_INPUT);
  
  // Before the timer is started, since its interrupt also writes to the DAC.
  dac_interface.Strobe();
  dac_interface.Send(0x10 | 0x0f);
  dac_interface.Send(0xff);
  
  audio_timer.set_prescaler(1);
  audio_timer.set_mode(TIMER_PWM_PHASE_CORRECT);
  audio_timer.Start();
  
  tuning_timer.set_mode(TIMER_NORMAL);
  tuning_timer.set_prescaler(1);
  tuning_timer.Start();
  tuning_timer.StartInputCapture();
}

int main(void) {
  Init();
  ui.FlushEvents();
  while (1) {
    signal_generator.Render();
    max_edges = signal_generator.data().audio.mode == AUDIO_MODE_NOISE ?
        kOverloadEdgesNoise : kOverloadEdges;
    
    // Handle UI events
    ui.DoEvents();
    // Again, since drawing the screen and analyzing the pitch take some time.
    signal_generator.Render();
    vco_tuner.Tick();
    cable_tester.Tick();
    signal_generator.TickCalibrationSave();
    settings_storage.Tick();
    
    // Process MIDI events
    while (midi_in_buffer.readable()) {
      midi_parser.PushByte(midi_in_buffer.ImmediateRead());
    }
  }
}
