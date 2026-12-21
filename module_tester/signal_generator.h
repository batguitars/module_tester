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
//
// -----------------------------------------------------------------------------
//
// Signal generator.

#ifndef MODULE_TESTER_SIGNAL_GENERATOR_H_
#define MODULE_TESTER_SIGNAL_GENERATOR_H_

#include <avr/pgmspace.h>

#include "avrlib/base.h"
#include "avrlib/ring_buffer.h"

#include "module_tester/note_stack.h"

namespace module_tester {

enum ClockResolution {
  CLOCK_RESOLUTION_1_PPQN,
  CLOCK_RESOLUTION_4_PPQN,
  CLOCK_RESOLUTION_8_PPQN,
  CLOCK_RESOLUTION_24_PPQN
};

enum PulseDuration {
  PULSE_DURATION_1_MS,
  PULSE_DURATION_2_MS,
  PULSE_DURATION_5_MS,
  PULSE_DURATION_10_MS,
  PULSE_DURATION_5_PERCENT,
  PULSE_DURATION_10_PERCENT,
  PULSE_DURATION_20_PERCENT,
  PULSE_DURATION_50_PERCENT,
};

enum Period {
  PERIOD_10_MS,
  PERIOD_20_MS,
  PERIOD_50_MS,
  PERIOD_100_MS,
  PERIOD_200_MS,
  PERIOD_500_MS,
  PERIOD_1_S,
  PERIOD_2_S,
  PERIOD_5_S,
  PERIOD_10_S
};

// What the screen shows after a long time without buttons or encoder.
enum ScreensaverMode {
  SCREENSAVER_TEXT,
  SCREENSAVER_ANIMATION,
  SCREENSAVER_BLANK,
  SCREENSAVER_OFF,
};

// Delay of the screensaver, as shown. The byte stores (delay + 3) % 6, so that
// 0, the value saved by older versions, is 10 minutes.
enum ScreensaverDelay {
  SCREENSAVER_DELAY_1_MIN,
  SCREENSAVER_DELAY_2_MIN,
  SCREENSAVER_DELAY_5_MIN,
  SCREENSAVER_DELAY_10_MIN,
  SCREENSAVER_DELAY_30_MIN,
  SCREENSAVER_DELAY_1_H,
};
static const uint8_t kNumScreensaverDelays = 6;
static const uint8_t kScreensaverModeMask = 0x03;
static const uint8_t kScreensaverDelayShift = 2;

enum GateMidiMode {
  GATE_MIDI_MODE_OFF,
  GATE_MIDI_MODE_GATE,
  GATE_MIDI_MODE_TRIGGER,
};

enum CvMode {
  CV_MODE_TRIANGLE_LFO,
  CV_MODE_SQUARE_LFO,
  CV_MODE_RAMP_UP_LFO,
  CV_MODE_RAMP_DOWN_LFO,
  CV_MODE_SINE_LFO,
  CV_MODE_1_OCTAVE_ARP,
  CV_MODE_2_OCTAVE_ARP,
  CV_MODE_CHROMATIC_SCALE_ARP,
  CV_MODE_MAJOR_SCALE_ARP,
  CV_MODE_MINOR_SCALE_ARP,
  CV_MODE_MAJOR_PENTATONIC_ARP,
  CV_MODE_MINOR_PENTATONIC_ARP,
  CV_MODE_C1_NOTE,
  CV_MODE_C3_NOTE,
  CV_MODE_FIXED,
  // At the end, since the values are saved.
  CV_MODE_HARMONIC_MINOR_SCALE_ARP,
  CV_MODE_DORIAN_SCALE_ARP,
  CV_MODE_BLUES_SCALE_ARP,
  CV_MODE_WHOLE_TONE_SCALE_ARP
};

// Modes with a table of notes.
inline bool HasCvScaleTable(uint8_t mode) {
  return (mode >= CV_MODE_MAJOR_SCALE_ARP &&
          mode <= CV_MODE_MINOR_PENTATONIC_ARP) ||
      mode >= CV_MODE_HARMONIC_MINOR_SCALE_ARP;
}

// Arpeggios and scales.
inline bool IsCvScale(uint8_t mode) {
  return (mode >= CV_MODE_1_OCTAVE_ARP &&
          mode <= CV_MODE_MINOR_PENTATONIC_ARP) ||
      mode >= CV_MODE_HARMONIC_MINOR_SCALE_ARP;
}

enum CvStepSource {
  CV_STEP_SOURCE_PERIOD,
  CV_STEP_SOURCE_GATE_IN
};

enum GateSource {
  GATE_SOURCE_PERIOD,
  GATE_SOURCE_CV_STEP,
  GATE_SOURCE_MANUAL
};

enum AudioSweep {
  AUDIO_SWEEP_OFF,
  AUDIO_SWEEP_1_S,
  AUDIO_SWEEP_2_S,
  AUDIO_SWEEP_5_S,
  AUDIO_SWEEP_10_S
};

enum CvRange {
  CV_RANGE_PM_1V,
  CV_RANGE_PM_2V,
  CV_RANGE_PM_5V,
  CV_RANGE_0_1V,
  CV_RANGE_0_2V,
  CV_RANGE_0_5V
};

enum CvMidiMode {
  CV_MIDI_MODE_OFF,
  CV_MIDI_MODE_NOTE,
  CV_MIDI_MODE_VELOCITY,
  CV_MIDI_MODE_PITCH_BEND,
  CV_MIDI_MODE_MOD_WHEEL,
  // Notes, moved to the nearest note of the selected scale.
  CV_MIDI_MODE_SCALE,
};

enum AudioMode {
  AUDIO_MODE_SAW,
  AUDIO_MODE_SQUARE,
  AUDIO_MODE_TRIANGLE,
  AUDIO_MODE_SINE,
  AUDIO_MODE_NOISE
};

enum AudioEnvelopeMode {
  AUDIO_ENVELOPE_MODE_OFF,
  AUDIO_ENVELOPE_MODE_GATE,
  AUDIO_ENVELOPE_MODE_TRIGGER,
  // One-shot envelope with adjustable attack and decay.
  AUDIO_ENVELOPE_MODE_AD,
};

enum EnvelopeTime {
  ENVELOPE_TIME_1_MS,
  ENVELOPE_TIME_2_MS,
  ENVELOPE_TIME_5_MS,
  ENVELOPE_TIME_10_MS,
  ENVELOPE_TIME_20_MS,
  ENVELOPE_TIME_50_MS,
  ENVELOPE_TIME_100_MS,
  ENVELOPE_TIME_200_MS,
  ENVELOPE_TIME_500_MS,
  ENVELOPE_TIME_1_S,
  ENVELOPE_TIME_2_S,
  ENVELOPE_TIME_5_S
};

enum AdStage {
  AD_STAGE_IDLE,
  AD_STAGE_ATTACK,
  AD_STAGE_DECAY
};

enum AudioMidiMode {
  AUDIO_MIDI_MODE_OFF,
  AUDIO_MIDI_MODE_NOTE,
  AUDIO_MIDI_MODE_GATE,
  AUDIO_MIDI_MODE_ON,
};

struct ClockSettings {
  uint8_t tempo;
  ClockResolution resolution;
  PulseDuration pulse_duration;
  bool midi_mode;
};

struct GateSettings {
  Period period;
  PulseDuration pulse_duration;
  GateMidiMode midi_mode;
  // Not a gate setting: this byte was unused (always 0) before the screensaver,
  // so the settings saved by older versions keep their layout. Bits 0-1:
  // ScreensaverMode; bits 2-4: delay (see ScreensaverDelay); 0 is text after
  // 10 minutes.
  uint8_t screensaver;
};

struct CvSettings {
  CvMode mode;
  Period period;
  CvRange range;
  CvMidiMode midi_mode;
};

// Piecewise linear CV calibration, with one trim point every
// CV_CALIBRATION_STEP_MV millivolts from -5V to +5V. Supported values:
//   250  (41 points, default)
//   500  (21 points)
//   1000 (11 points)
// It can be changed here, or overridden from the makefile, for example with
// EXTRA_DEFINES += -DCV_CALIBRATION_STEP_MV=500 (then run "make clean").
// The EEPROM table is tagged with the step size, so changing it means the
// output has to be recalibrated (the trims start at 0 again).
#ifndef CV_CALIBRATION_STEP_MV
#define CV_CALIBRATION_STEP_MV 250
#endif

#if CV_CALIBRATION_STEP_MV == 250
// 1024 levels of 1/4096V = 0.25V.
static const uint8_t kCvCalibrationSegmentShift = 10;
#elif CV_CALIBRATION_STEP_MV == 500
static const uint8_t kCvCalibrationSegmentShift = 11;
#elif CV_CALIBRATION_STEP_MV == 1000
static const uint8_t kCvCalibrationSegmentShift = 12;
#else
#error "CV_CALIBRATION_STEP_MV must be 250, 500 or 1000"
#endif

static const uint8_t kCvCalibrationNumPoints =
    10000 / CV_CALIBRATION_STEP_MV + 1;
// Index of the 0V point.
static const int8_t kCvCalibrationZeroPoint = 5000 / CV_CALIBRATION_STEP_MV;

// Parameters used by the UI to edit the calibration table, one point at a
// time. "trim" mirrors the table entry for the selected point.
struct CvCalibrationSettings {
  uint8_t point;  // 0 = -5V, kCvCalibrationZeroPoint = 0V, last = +5V.
  // Unused, always 128: the trims are in the calibration table (see
  // SignalGenerator::calibration_trim()). Kept for the layout of the settings.
  uint8_t trim;
};

struct AudioSettings {
  AudioMode mode;
  uint8_t frequency;
  AudioEnvelopeMode envelope_mode;
  AudioMidiMode midi_mode;
};

enum SignalGeneratorParameter {
  SG_PRM_CLOCK_TEMPO,
  SG_PRM_CLOCK_RESOLUTION,
  SG_PRM_CLOCK_PULSE_DURATION,
  SG_PRM_CLOCK_MIDI_MODE,
  
  SG_PRM_GATE_PERIOD,
  SG_PRM_GATE_PULSE_DURATION,
  SG_PRM_GATE_MIDI_MODE,
  SG_PRM_SCREENSAVER,
  
  SG_PRM_CV_MODE,
  SG_PRM_CV_PERIOD,
  SG_PRM_CV_RANGE,
  SG_PRM_CV_MIDI_MODE,
  
  SG_PRM_AUDIO_MODE,
  SG_PRM_AUDIO_FREQUENCY,
  SG_PRM_AUDIO_ENVELOPE_MODE,
  SG_PRM_AUDIO_MIDI_MODE,

  SG_PRM_CV_CAL_POINT,
  SG_PRM_CV_CAL_TRIM,

  SG_PRM_CV_FIXED_LEVEL,

  SG_PRM_AUDIO_ATTACK,
  SG_PRM_AUDIO_DECAY,

  SG_PRM_CV_RANDOM,
  SG_PRM_CV_STEP_SOURCE,
  SG_PRM_CV_ROOT,
  SG_PRM_CV_OCTAVES,
  SG_PRM_CV_GLIDE,

  SG_PRM_CLOCK_DIVIDER,
  SG_PRM_CLOCK_SWING,

  SG_PRM_GATE_SOURCE,
  SG_PRM_GATE_STEPS,
  SG_PRM_GATE_FILLS,
  SG_PRM_GATE_PROBABILITY,
  SG_PRM_GATE_BURST,

  SG_PRM_AUDIO_SWEEP,
  SG_PRM_AUDIO_LEVEL,

  SG_PRM_MIDI_CHANNEL,
  SG_PRM_RESET_CONFIRM,
};

// Same as avrlib::RingBuffer, but a group of samples can be written directly in
// the buffer. Storing the position after each sample takes too much time.
template<typename Specs>
class SampleBuffer {
 public:
  enum { size = Specs::buffer_size };

  static inline uint8_t writable() {
    return (read_ptr_ - write_ptr_ - 1) & (size - 1);
  }
  // The caller must write samples at this address, then call Commit(). They must
  // not go past the end of the buffer.
  static inline uint16_t* write_position() { return &buffer_[write_ptr_]; }
  static inline void Commit(uint8_t num_samples) {
    // The samples must be in memory before the interrupt can read them.
    __asm__ __volatile__ ("" : : : "memory");
    write_ptr_ = (write_ptr_ + num_samples) & (size - 1);
  }
  // Number of samples before the end of the buffer.
  static inline uint8_t until_end() { return size - write_ptr_; }
  // Writes a sample after the position, which the interrupt can't read yet.
  static inline void Poke(uint8_t offset, uint16_t value) {
    buffer_[(write_ptr_ + offset) & (size - 1)] = value;
  }
  static inline void Overwrite(uint16_t value) {
    *write_position() = value;
    Commit(1);
  }
  static inline uint16_t ImmediateRead() {
    uint8_t r = read_ptr_;
    uint16_t result = buffer_[r];
    read_ptr_ = (r + 1) & (size - 1);
    return result;
  }

 private:
  static uint16_t buffer_[size];
  static volatile uint8_t read_ptr_;
  static volatile uint8_t write_ptr_;
};

template<typename T> volatile uint8_t SampleBuffer<T>::read_ptr_ = 0;
template<typename T> volatile uint8_t SampleBuffer<T>::write_ptr_ = 0;
template<typename T> uint16_t SampleBuffer<T>::buffer_[];

struct AudioBufferSpecs {
  typedef uint16_t Value;
  enum {
    buffer_size = 128,
    data_size = 16,
  };
};

struct CvBufferSpecs {
  typedef uint16_t Value;
  enum {
    buffer_size = 32,
    data_size = 16,
  };
};


static const uint8_t kAudioBlockSize = 40;
static const uint8_t kCvBlockSize = 10;

struct SignalGeneratorSettings {
  ClockSettings clock;
  GateSettings gate;
  CvSettings cv;
  AudioSettings audio;
  CvCalibrationSettings cv_calibration;
  // Voltage output in CV_MODE_FIXED, in 50mV steps: 0 = -5V, 100 = 0V,
  // 200 = +5V.
  uint8_t cv_fixed_level;
  // Used in AUDIO_ENVELOPE_MODE_AD.
  EnvelopeTime audio_attack;
  EnvelopeTime audio_decay;
  // Jump to random positions in the CV cycle instead of playing it in order.
  bool cv_random;
  CvStepSource cv_step_source;
  uint8_t cv_root;  // Semitones above 1V.
  uint8_t cv_octaves;
  uint8_t cv_glide;  // 0 is off, then EnvelopeTime + 1.
  uint8_t clock_divider;
  uint8_t clock_swing;  // 50 is no swing.
  GateSource gate_source;
  uint8_t gate_steps;
  uint8_t gate_fills;
  uint8_t gate_probability;  // In 5% steps.
  uint8_t gate_burst;
  AudioSweep audio_sweep;
  uint8_t audio_level;  // In 5% steps.
  uint8_t midi_channel;  // 0 is all channels, otherwise 1 to 16.
  uint8_t reset_confirm;  // Set after the first click on "reset".
};

struct SignalGeneratorState {
  uint32_t clock_phase;
  uint32_t clock_phase_increment;
  
  uint32_t gate_phase;
  uint32_t gate_phase_increment;
  
  uint32_t cv_phase;
  uint32_t cv_phase_increment;
  uint32_t cv_rng;
  uint32_t cv_random_phase;  // Held until the next step.
  uint8_t cv_step;
  uint32_t cv_held_phase;  // LFO position sampled by the gate input.
  uint32_t cv_step_length;  // In CV samples.
  int32_t cv_step_timer;
  int32_t cv_glide_level;  // Output of the glide, in levels << 14.
  volatile uint8_t cv_trigger;

  uint32_t clock_swing_increment[2];
  uint8_t clock_swing_half;
  uint8_t clock_divider_counter;

  uint32_t gate_rng;
  uint32_t burst_phase;
  uint8_t burst_remaining;
  uint8_t gate_step;
  bool gate_step_active;

  uint32_t audio_sweep_phase;
  
  uint32_t audio_phase;
  uint32_t audio_phase_increment;
  uint16_t audio_midi_note;
  
  uint16_t clock_pulse;
  uint16_t clock_pulse_duration;
  uint16_t clock_pulse_ratio;
  
  uint16_t gate_pulse;
  uint16_t gate_pulse_duration;
  uint16_t gate_pulse_ratio;
  
  uint16_t audio_envelope_phase;
  
  // Attack/decay envelope.
  AdStage ad_stage;
  uint16_t ad_level;
  uint16_t ad_decay_phase;
  
  uint16_t clock_prescaler;
  uint8_t trigger_count;
  uint8_t gate_state;
  uint8_t last_midi_note;
};

class SignalGenerator {
 public:
  typedef void (*AudioRenderFn)();

  SignalGenerator() { }
  ~SignalGenerator() { }
  
  static void Init();
  static void Render();
  // Whether there is no room for another block: true after Render(), unless it
  // is late.
  static bool buffers_full() {
    return audio_buffer_.writable() < kAudioBlockSize &&
        cv_buffer_.writable() < kCvBlockSize;
  }
  
  static uint16_t ReadAudioSample() {
    return audio_buffer_.ImmediateRead();
  }
  
  static uint16_t ReadCvSample() {
    return cv_buffer_.ImmediateRead();
  }
  
  static const SignalGeneratorSettings& data() { return data_; }
  static SignalGeneratorSettings* mutable_data() { return &data_; }

  static inline void RaiseClockPulse() {
    state_.clock_pulse = state_.clock_pulse_duration;
  }
  static inline bool DecreaseClockPulse() {
    bool result = false;
    if (state_.clock_pulse) {
      result = true;
      --state_.clock_pulse;
    }
    return result;
  }
  // Called by the DAC interrupt for each (prescaled) MIDI clock pulse.
  static inline void MidiClockPulse() {
    if (++state_.clock_divider_counter >= data_.clock_divider) {
      state_.clock_divider_counter = 0;
      RaiseClockPulse();
    }
  }
  // Called when MIDI Start is received, with interrupts disabled: the next
  // pulse will not be skipped by the divider.
  static inline void RestartMidiClock() {
    state_.clock_divider_counter = data_.clock_divider - 1;
  }
  static inline uint8_t clock_prescaler() { return state_.clock_prescaler; }

  static void LoadCalibration();
  // Saves the calibration table in the background: TickCalibrationSave() writes
  // at most one byte each time, and never waits.
  static void SaveCalibration();
  static void TickCalibrationSave();
  // Restores the default settings, but not the calibration.
  static void ResetSettings();
  // Keeps the selected point within the table.
  static void SyncCalibration();
  // Trim of the selected point, in 1/8 DAC codes (0.375mV); + raises the
  // voltage.
  static inline int16_t calibration_trim() {
    return cv_calibration_trim_[data_.cv_calibration.point];
  }
  static void set_calibration_trim(int16_t trim);
  static inline void IncrementCalibrationTrim(int8_t increment) {
    set_calibration_trim(calibration_trim() + increment);
  }
  // Number of points which have a trim of 0: probably not calibrated.
  static uint8_t NumUntrimmedPoints();
  static inline bool cv_calibration_mode() {
    return cv_calibration_mode_;
  }
  static inline void set_cv_calibration_mode(bool mode) {
    cv_calibration_mode_ = mode;
  }

  // Sends a burst of gates right now.
  static void FireBurst() {
    state_.burst_remaining = data_.gate_burst;
    state_.burst_phase = 0xffffffff;
  }
  // Sends the signals of the cable and self test on all outputs.
  static void set_test_mode(bool test_mode) {
    test_mode_ = test_mode;
  }
  static inline bool test_mode() { return test_mode_; }
  // Forces the CV output to a multiple of 0.5V (VCO tuning helper).
  static void set_tuning_level(bool enabled, uint8_t half_volts) {
    tuning_enabled_ = enabled;
    tuning_half_volts_ = half_volts;
  }

  static void NoteOn(uint8_t note, uint8_t velocity);
  static void NoteOff(uint8_t note);
  static void AllNotesOff() {
    note_stack_.Clear();
  }
  // Also cuts the envelope and the gate pulse.
  static void AllSoundOff();
  static void ResetControllers() {
    pitch_bend_ = 8192;
    modulation_ = 0;
  }
  static inline void PitchBend(uint16_t pitch_bend) {
    pitch_bend_ = pitch_bend;
  }
  static inline void Modulation(uint8_t modulation) {
    modulation_ = modulation;
  }
  static void Trigger() {
    ++state_.trigger_count;
    state_.cv_trigger = 1;
  }
  static void set_gate_state(uint8_t gate_state) {
    state_.gate_state = gate_state;
  }

 private:
  static void UpdateIncrements();

  static void RenderClock();
  static uint32_t ConvertClockPhase(uint32_t phase);
  static void RenderGate();
  static void RenderCv();
  static void OnCvStep(uint8_t i, uint32_t phase);
  template<uint8_t mode>
  static void RenderLfo(int16_t minimum, uint16_t span);
  static int16_t ExtrapolateCalibration(int16_t level);
  static void RenderTest();
  static void CalibrateCv();
  static void UpdateCalibrationCode(uint8_t point);
  static void UpdateDacCorrection();
  static int16_t DacCorrection(int16_t code_times_8);
  
  static void UpdateAdEnvelope(bool trigger);
  static uint16_t EnvelopeLevel(uint16_t phase);
  static void PrepareAmplitude();
  static uint8_t NumAudioGroups(uint8_t num_samples);
  static void UpdateSweep();
  static bool NextGateStep();
  static uint16_t GatePulseLength(uint32_t interval);
  static uint8_t NumCvSteps();
  static int16_t ScaleLevel(uint8_t step);
  // Table of notes of the selected scale, or NULL if it has none.
  static const prog_uint8_t* ScaleTable(uint8_t* size);
  static int16_t QuantizeNote(uint8_t note);
  static void ApplyGlide();
  static uint16_t DitherCvCode(int16_t code_times_8, uint8_t* error);
  static void RenderAudioBandLimited();
  static void RenderAudioSine();
  static void RenderAudioNoise();
  
  static uint16_t cv_samples_[kCvBlockSize];
  // Requested CV, in 1/4096V (see kCvLevelsPerVolt), before calibration.
  static int16_t cv_levels_[kCvBlockSize];
  static int16_t last_note_value_;
  // Dither of the CV output: level of the last sample, and remainder of its
  // rounding to a DAC code, in 1/8 codes.
  static int16_t cv_dither_level_;
  static uint8_t cv_dither_error_;
  
  static SignalGeneratorSettings data_;
  static SignalGeneratorState state_;
  
  static SampleBuffer<AudioBufferSpecs> audio_buffer_;
  static SampleBuffer<CvBufferSpecs> cv_buffer_;
  
  static uint16_t pitch_bend_;
  static uint8_t modulation_;
  static bool cv_calibration_mode_;
  static uint8_t calibration_write_index_;
  static volatile bool test_mode_;
  static bool tuning_enabled_;
  static uint8_t tuning_half_volts_;
  // Bit n is set when a CV step starts at sample n of the block.
  static uint16_t cv_stepped_;
  // Trims for each point, in 1/8 DAC codes.
  static int16_t cv_calibration_trim_[kCvCalibrationNumPoints];
  // Calibrated DAC code for each point, in 1/8 DAC codes.
  static int16_t cv_calibration_code_[kCvCalibrationNumPoints];
  // The same, without the periodic error of the DAC: this is interpolated.
  static int16_t cv_calibration_base_[kCvCalibrationNumPoints];
  // Size of the periodic error of the DAC, peak to peak, in 1/8 DAC codes.
  static int8_t dac_correction_;
  
  static const AudioRenderFn fn_table_[];
  
  static NoteStack<10> note_stack_;
  
  DISALLOW_COPY_AND_ASSIGN(SignalGenerator);
};

extern SignalGenerator signal_generator;

}  // namespace module_tester

#endif  // MODULE_TESTER_SIGNAL_GENERATOR_H_
