// Tests of the CV output, which run on a PC: "make -f tests/makefile".
//
// The firmware code is included as it is. The DAC and the output stage are
// replaced by a model, with gain, offset and periodic errors.
//
// int has 32 bits on a PC, but 16 bits on the AVR: an overflow of a 16-bit
// computation is not detected here.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <avr/eeprom.h>
#include <avr/pgmspace.h>

// The AVR has no padding in structures, and they are saved in the EEPROM.
#pragma pack(push, 1)
#define private public
#include "module_tester/signal_generator.h"
#undef private
#include "module_tester/signal_generator.cc"
#pragma pack(pop)

uint8_t eeprom[2048];

using namespace module_tester;

typedef SignalGenerator Sg;

static int num_errors = 0;

#define CHECK(condition, ...) \
  do { \
    if (!(condition)) { \
      ++num_errors; \
      printf("%s:%d: %s: ", __FILE__, __LINE__, #condition); \
      printf(__VA_ARGS__); \
      printf("\n"); \
    } \
  } while (0)

// All errors in mV at the output, for which a DAC code is 3mV.
struct Dac {
  double gain;  // Relative error.
  double offset;
  double periodic;  // Peak to peak, with a period of 128 codes.

  double Output(double code) const {
    double phase = fmod(code, 128.0) / 128.0;
    return (2048 - code) * 3.0 * (1.0 + gain) + offset -
        periodic * 2.0 * fabs(phase - 0.5);
  }
};

// Average code, as a voltmeter would see it.
static double RenderCode() {
  double sum = 0;
  for (int block = 0; block < 9; ++block) {
    Sg::RenderCv();
    // The first block has the end of the previous voltage.
    for (int i = 0; block && i < kCvBlockSize; ++i) {
      sum += Sg::cv_samples_[i];
    }
  }
  return sum / (8 * kCvBlockSize);
}

static double RenderVoltage(const Dac& dac) {
  double sum = 0;
  for (int block = 0; block < 9; ++block) {
    Sg::RenderCv();
    for (int i = 0; block && i < kCvBlockSize; ++i) {
      sum += dac.Output(Sg::cv_samples_[i]);
    }
  }
  return sum / (8 * kCvBlockSize);
}

static void Reset() {
  memset(eeprom, 0xff, sizeof(eeprom));
  Sg::Init();
}

static void FinishSave() {
  for (int i = 0; i < 200; ++i) {
    Sg::TickCalibrationSave();
  }
}

// What the user does with a voltmeter.
static void Calibrate(const Dac& dac) {
  Sg::set_cv_calibration_mode(true);
  for (int point = 0; point < kCvCalibrationNumPoints; ++point) {
    Sg::mutable_data()->cv_calibration.point = point;
    double target = (point - kCvCalibrationZeroPoint) * CV_CALIBRATION_STEP_MV;
    int best_trim = 0;
    double best_error = 1e9;
    for (int trim = -250; trim <= 250; ++trim) {
      Sg::set_calibration_trim(trim);
      double error = fabs(RenderVoltage(dac) - target);
      if (error < best_error) {
        best_error = error;
        best_trim = trim;
      }
    }
    Sg::set_calibration_trim(best_trim);
    CHECK(best_error < 0.3, "point %d: %.2fmV", point, best_error);
  }
  Sg::SaveCalibration();
  FinishSave();
  Sg::set_cv_calibration_mode(false);
}

// Largest error of the "fixed" mode, in mV.
static double FixedError(const Dac& dac) {
  double max_error = 0;
  Sg::mutable_data()->cv.mode = CV_MODE_FIXED;
  for (int level = 0; level <= 200; ++level) {
    Sg::mutable_data()->cv_fixed_level = level;
    double error = fabs(RenderVoltage(dac) - (level - 100) * 50.0);
    if (error > max_error) {
      max_error = error;
    }
  }
  return max_error;
}

static void TestUncalibrated() {
  Reset();
  CHECK(Sg::dac_correction_ == 0, "%d", Sg::dac_correction_);
  CHECK(Sg::NumUntrimmedPoints() == kCvCalibrationNumPoints, "%d",
      Sg::NumUntrimmedPoints());
  Dac perfect = { 0, 0, 0 };
  double error = FixedError(perfect);
  CHECK(error < 0.8, "%.2fmV", error);
}

static void TestCalibration() {
  static const Dac dacs[] = {
    { 0, 10, 0 },
    { 0.013, -14, 0 },
    { 0.013, -14, 19 },
    { -0.01, 20, 19 },
    { 0.005, 5, 35 },
    { 0.013, -14, -19 },
  };
  for (size_t i = 0; i < sizeof(dacs) / sizeof(dacs[0]); ++i) {
    Reset();
    Calibrate(dacs[i]);
    double error = FixedError(dacs[i]);
    double size = Sg::dac_correction_ * 0.375;
    printf("dac %d: periodic error %.1fmV, estimated %.1fmV, "
        "largest error %.2fmV\n", int(i), dacs[i].periodic, size, error);
    CHECK(fabs(size - dacs[i].periodic) < 1.5, "%.2fmV", size);
    CHECK(error < 2.0, "%.2fmV", error);

    // The calibration is kept when the module restarts.
    int16_t trim[kCvCalibrationNumPoints];
    memcpy(trim, Sg::cv_calibration_trim_, sizeof(trim));
    memset(Sg::cv_calibration_trim_, 0, sizeof(trim));
    Sg::Init();
    CHECK(!memcmp(trim, Sg::cv_calibration_trim_, sizeof(trim)), "reload");
    double reloaded = FixedError(dacs[i]);
    CHECK(reloaded == error, "%.2fmV", reloaded);
  }
}

static void TestPartialCalibration() {
  // No correction from a calibration which is not finished.
  Reset();
  for (int i = 0; i < kCvCalibrationNumPoints / 2; ++i) {
    Sg::mutable_data()->cv_calibration.point = i;
    Sg::set_calibration_trim(i & 1 ? 60 : 20);
  }
  Sg::SaveCalibration();
  CHECK(Sg::dac_correction_ == 0, "%d", Sg::dac_correction_);
}

static void TestOldCalibration() {
  // Whole codes, offset by 128, at address 0.
  Reset();
  eeprom[0] = 0xcc;
  for (int i = 0; i < kCvCalibrationNumPoints; ++i) {
    eeprom[1 + i] = 128 + i - 20;
  }
  Sg::LoadCalibration();
  for (int i = 0; i < kCvCalibrationNumPoints; ++i) {
    CHECK(Sg::cv_calibration_trim_[i] == 8 * (i - 20), "point %d: %d", i,
        Sg::cv_calibration_trim_[i]);
  }
  // It is kept for older firmware when the new table is saved.
  uint8_t old_table[42];
  memcpy(old_table, eeprom, sizeof(old_table));
  Sg::SaveCalibration();
  FinishSave();
  CHECK(eeprom[448] == 0xdc, "%x", eeprom[448]);
  CHECK(!memcmp(old_table, eeprom, sizeof(old_table)), "old table changed");
  // An invalid table is ignored.
  Reset();
  eeprom[0] = 0xcc;
  eeprom[1] = 0;
  Sg::LoadCalibration();
  CHECK(Sg::NumUntrimmedPoints() == kCvCalibrationNumPoints, "%d",
      Sg::NumUntrimmedPoints());
}

static void TestDither() {
  // Only the two nearest codes are used, and their average is exact.
  for (int code_times_8 = 8000; code_times_8 < 8064; ++code_times_8) {
    Sg::cv_dither_error_ = 4;
    int sum = 0;
    for (int i = 0; i < 8; ++i) {
      int code = Sg::DitherCvCode(code_times_8, &Sg::cv_dither_error_);
      CHECK(code == code_times_8 / 8 || code == (code_times_8 + 7) / 8,
          "%d for %d/8", code, code_times_8);
      sum += code;
    }
    CHECK(sum == code_times_8, "%d for %d", sum, code_times_8);
  }
  CHECK(Sg::DitherCvCode(-100, &Sg::cv_dither_error_) == 0, "lower limit");
  CHECK(Sg::DitherCvCode(32760, &Sg::cv_dither_error_) == 4095, "upper limit");
}

static void TestNotes() {
  // 1V/octave, with note 36 at 0V.
  Reset();
  Sg::mutable_data()->cv.midi_mode = CV_MIDI_MODE_NOTE;
  for (int note = 0; note <= 96; ++note) {
    Sg::NoteOn(note, 100);
    double error = (2048 - RenderCode()) * 3.0 - (note - 36) * 1000.0 / 12;
    CHECK(fabs(error) < 0.8, "note %d: %.2fmV", note, error);
    Sg::NoteOff(note);
  }
}

int main() {
  TestUncalibrated();
  TestCalibration();
  TestPartialCalibration();
  TestOldCalibration();
  TestDither();
  TestNotes();
  if (num_errors) {
    printf("%d errors\n", num_errors);
    return 1;
  }
  printf("All tests passed\n");
  return 0;
}
