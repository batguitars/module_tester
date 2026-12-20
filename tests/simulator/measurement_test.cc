// Tests of the inputs in the simulator: frequency, VCO tuner, drift, pulses,
// delay, cable test, MIDI monitor, and signals which are too fast.

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

#include "tests/simulator/test.h"

// Between two samples of the gate input, and the resolution of the times.
static const double kTickMs = 510.0 * 1000 / kCpuFrequency;

static void StartAndWatch(Module* m) {
  Start(m);
  WatchBuffers(m);
}

// What follows the name of a line of the current sub-page.
static std::string Read(Module* m, const std::string& name) {
  int row = m->SelectLine(name);
  CHECK(row >= 0, "no line %s: %s", name.c_str(), m->screen().c_str());
  if (row < 0) {
    return "";
  }
  // Not while the display is being updated.
  std::string line;
  for (int i = 0; i < 5 && line != m->line(row); ++i) {
    line = m->line(row);
    m->Run(20);
  }
  std::string text = line.substr(1 + name.size());
  size_t start = text.find_first_not_of(' ');
  return start == std::string::npos ? "" : text.substr(start);
}

static void CheckNumber(Module* m, const std::string& name, double expected,
                        double tolerance, const char* unit) {
  std::string text = Read(m, name);
  char* end = NULL;
  double value = strtod(text.c_str(), &end);
  CHECK(fabs(value - expected) <= tolerance && !strcmp(end, unit),
      "%s: %s instead of %.3f%s", name.c_str(), text.c_str(), expected, unit);
}

static void CheckText(Module* m, const std::string& name,
                      const std::string& expected) {
  std::string text = Read(m, name);
  CHECK(text == expected, "%s: %s instead of %s", name.c_str(), text.c_str(),
      expected.c_str());
}

// Frequency -------------------------------------------------------------------

static void TestFrequency() {
  static const struct {
    double frequency;
    const char* note;
  } signals[] = {
    { 5, "----" }, { 7.9, "----" }, { 27.5, "A0 +0" }, { 100, NULL }, { 261.63, "C4 +0" },
    { 440, "A4 +0" }, { 445, "A4 +19" }, { 1234.56, NULL }, { 9000, NULL },
    // The last MIDI note is G9, 12543.85Hz.
    { 12700, "G9 +21" }, { 13200, "----" }, { 13700, "----" },
  };
  Module m(chip, hex_file);
  StartAndWatch(&m);
  GoTo(&m, "FREQUENCY");
  for (size_t i = 0; i < sizeof(signals) / sizeof(signals[0]); ++i) {
    double frequency = signals[i].frequency;
    m.SetOscillator(INPUT_AUDIO, frequency);
    m.Run(900);
    CheckNumber(&m, "freq", frequency, 0.006 + frequency * 2e-5, "Hz");
    if (signals[i].note) {
      std::string note = Read(&m, "note");
      // Within a rounding error of 0 cents.
      std::string other = signals[i].note;
      std::replace(other.begin(), other.end(), '+', '-');
      CHECK(note == signals[i].note || note == other, "%.2fHz: %s", frequency,
          note.c_str());
    }
  }
  // All the measurements, since an edge can come at the same time as the
  // overflow of the timer.
  m.SelectLine("freq");
  m.SetOscillator(INPUT_AUDIO, 7001.3);
  m.Run(900);
  for (int i = 0; i < 60; ++i) {
    m.Run(100);
    double frequency = atof(m.line(0).substr(5).c_str());
    CHECK(fabs(frequency - 7001.3) < 0.15, "%s", m.screen().c_str());
  }
  // Too high, until it is well below the limit.
  m.SetOscillator(INPUT_AUDIO, 16000);
  m.Run(900);
  CheckText(&m, "note", "too high");
  CheckText(&m, "freq", "too high");
  // The encoder is not turned here: at this frequency, there is not enough time
  // to draw the whole screen again for each step.
  m.SetOscillator(INPUT_AUDIO, 11800);
  m.Run(900);
  CHECK(fabs(atof(m.line(0).substr(5).c_str()) - 11800) < 0.25, "%s",
      m.screen().c_str());
  // The first line as a note, then as an interval.
  m.SetOscillator(INPUT_AUDIO, 440);
  m.SelectLine("freq");
  m.Click();
  m.Turn(1);
  m.Run(600);
  CHECK(m.line(0).find("note") == 1 && m.line(1).find("freq") == 1 &&
      m.line(1).find(" 440.00Hz") != std::string::npos, "%s",
      m.screen().c_str());
  m.Turn(1);
  m.Run(900);
  m.SetOscillator(INPUT_AUDIO, 660);
  m.Run(900);
  CHECK(m.line(0).find("int.") == 1 &&
      abs(atoi(m.line(0).c_str() + m.line(0).find_last_of(" >") + 1) - 702) <= 1,
      "%s", m.screen().c_str());
  CheckHealth(m, "frequency");
}

static void PrintLoad(Module* m, const char* shape, double frequency) {
  printf("  %-5s %6.0fHz on the audio input: interrupts use %.1f%% of the CPU "
      "time, lowest buffer levels: audio %d/127, CV %d/31\n", shape, frequency,
      m->InterruptLoad() * 100, m->TakeLowestLevel(0), m->TakeLowestLevel(1));
}

// The input takes CPU time from the outputs, which must have no gap, up to the
// frequency at which it is ignored.
static void TestBusyInput() {
  static const struct {
    const char* shape;
    const char* mode;
    double frequency;
  } settings[] = {
    { "sine", "sine", 13800 },
    { "saw", "sine", 13800 },
    { "saw", "chrm.scl", 13800 },
    { "noise", "sine", 9800 },
  };
  for (int i = 0; i < 4; ++i) {
    Module m(chip, hex_file, CalibratedEeprom(DacModel{ 0.013, -14, 19 }));
    StartAndWatch(&m);
    const char* shape = settings[i].shape;
    Set(&m, "AUDIO", "shape", shape);
    for (int heavy = 0; heavy < 2; ++heavy) {
      if (heavy) {
        // The slowest settings.
        m.SetInput(INPUT_AUDIO, false);
        Set(&m, "CV", "period", "10ms");
        Set(&m, "CV", "mode", settings[i].mode);
        Set(&m, "CV", "glide", "2ms");
        Set(&m, "CLOCK", "tempo", "240");
        Set(&m, "GATE", "period", "10ms");
        Set(&m, "AUDIO", "sweep", "1s");
        Set(&m, "ENVELOPE", "envel.", "trigger");
        m.SetOscillator(INPUT_GATE, 5);
      }
      // The slowest page to draw.
      GoTo(&m, "FREQUENCY");
      m.Run(900);
      for (int j = 1; j <= 2; ++j) {
        double frequency = settings[i].frequency * j / 2;
        m.SetOscillator(INPUT_AUDIO, frequency);
        m.Run(200);
        m.InterruptLoad();
        m.TakeLowestLevel(0);
        m.TakeLowestLevel(1);
        m.Run(1500);
        // Each step draws the whole screen again.
        m.Turn(10, 16);
        m.Turn(-10, 16);
        CHECK(m.screen().find("too high") == std::string::npos, "%s",
            m.screen().c_str());
        PrintLoad(&m, shape, frequency);
      }
      CheckHealth(m, shape);
    }
    m.SetInput(INPUT_GATE, false);
    m.Press(BUTTON_CLOCK_OUT);
    CHECK(m.leds() == 1, "%s", m.screen().c_str());
  }
}

// An input which is too fast is ignored, and the outputs still work.
static void TestOverload() {
  static const double frequencies[] = { 15000, 20000, 60000, 200000 };
  Module m(chip, hex_file);
  StartAndWatch(&m);
  GoTo(&m, "FREQUENCY");
  m.Run(900);
  for (int i = 0; i < 4; ++i) {
    m.SetOscillator(INPUT_AUDIO, frequencies[i]);
    m.SetOscillator(INPUT_GATE, 2000);
    m.Run(300);
    m.ClearEdges();
    m.InterruptLoad();
    m.TakeLowestLevel(0);
    m.TakeLowestLevel(1);
    m.Run(1000);
    PrintLoad(&m, "sine", frequencies[i]);
    // 48 pulses per second.
    int num_edges = m.edges(OUTPUT_CLOCK).size();
    CHECK(abs(num_edges - 96) <= 2, "%.0fHz: %d edges", frequencies[i],
        num_edges);
    CHECK(m.screen().find("too high") != std::string::npos, "%.0fHz: %s",
        frequencies[i], m.screen().c_str());
    CheckHealth(m, "overload");
  }
  // The LED of the gate input also shows its state.
  m.SetInput(INPUT_GATE, false);
  m.Press(BUTTON_CLOCK_OUT);
  CHECK(m.leds() == 1 && m.line(0).find("CLOCK ") == 0, "%02x, %s", m.leds(),
      m.screen().c_str());
}

// Tuner -----------------------------------------------------------------------

// base: frequency at 0V. scale: octaves per volt.
static std::function<double()> Vco(Module* m, double base, double scale) {
  return [m, base, scale]() { return base * pow(2, m->cv() * scale); };
}

static void TestTuner() {
  static const struct {
    double cents_per_volt;  // Error.
    const char* advice;
  } vcos[] = {
    { 0, "scale ok" }, { 12, "scale dn" }, { -7.5, "scale up" }
  };
  Module m(chip, hex_file);
  Start(&m);
  // Also during the computations after the last note.
  WatchBuffers(&m);
  GoTo(&m, "TUNER");
  for (int i = 0; i < 3; ++i) {
    double error = vcos[i].cents_per_volt;
    m.SetOscillator(INPUT_AUDIO, Vco(&m, 110, 1 + error / 1200));
    CHECK(m.SelectLine("tune") == 0, "%s", m.screen().c_str());
    m.Click();
    m.Run(300);
    CHECK(m.line(0).find("tune 2.0V") == 1, "%s", m.screen().c_str());
    double start = m.cycle();
    CHECK(m.WaitForText(vcos[i].advice, 12000), "%s instead of %s",
        m.screen().c_str(), vcos[i].advice);
    m.Run(100);
    printf("  %+.1f cents/V: %s after %.1fs\n", error, m.screen().c_str(),
        (m.cycle() - start) / kCpuFrequency);
    double measured = atof(m.line(0).substr(10).c_str());
    CHECK(fabs(measured - error) <= 0.21, "%s instead of %+.1f",
        m.screen().c_str(), error);
    // Furthest from 2V. The CV is within 0.4mV, or 0.5 cents.
    double worst = atof(m.line(1).substr(m.line(1).find('w') + 1).c_str());
    CHECK(fabs(fabs(worst) - fabs(2 * error)) <= 1.1, "%s", m.screen().c_str());
    double low = 0;
    double high = 0;
    std::string ends = Read(&m, "ends");
    CHECK(sscanf(ends.c_str(), "%lf/%lfct", &low, &high) == 2 &&
        fabs(low + 2 * error) <= 1.1 && fabs(high - 2 * error) <= 1.1, "%s",
        ends.c_str());
    CheckNumber(&m, "moved", 0, 0.3, "ct");
    if (i == 1) {
      // It continues on the next sub-page.
      m.Press(BUTTON_AUDIO_IN);
      m.Run(900);
      for (int j = 0; j < 9; ++j) {
        char name[8];
        sprintf(name, "%d.%dV", j / 2, j % 2 * 5);
        if (j == 4) {
          CheckNumber(&m, name, 440 * pow(2, 24 / 1200.0), 0.3, "Hz");
        } else {
          CheckNumber(&m, name, (j - 4) * 0.5 * error, 0.8, "ct");
        }
      }
      GoTo(&m, "TUNER");
    }
    // Stops, with the result still on the screen.
    if (m.line(m.SelectLine("tune")).find("off") == std::string::npos) {
      m.Click();
    }
    CHECK(m.line(0).find("tune off") == 1, "%s", m.screen().c_str());
  }
  int audio_level = m.TakeLowestLevel(0);
  printf("  lowest buffer levels: audio %d/127, CV %d/31\n", audio_level,
      m.TakeLowestLevel(1));
  CheckHealth(m, "tuner");
}

static void TestTunerProblems() {
  Module m(chip, hex_file);
  Start(&m);
  WatchBuffers(&m);
  GoTo(&m, "TUNER");
  m.SelectLine("tune");
  m.Click();
  CHECK(m.WaitForText("no signal", 3000), "%s", m.screen().c_str());
  // 20kHz at 2V.
  m.SetOscillator(INPUT_AUDIO, Vco(&m, 5000, 1));
  CHECK(m.WaitForText("too high", 3000), "%s", m.screen().c_str());
  // Periods of different lengths.
  srand(1);
  m.SetOscillator(INPUT_AUDIO, []() { return 300 + rand() % 300; });
  CHECK(m.WaitForText("unstable", 6000), "%s", m.screen().c_str());
  m.SetOscillator(INPUT_AUDIO, 440);
  CHECK(m.WaitForText("no CV?", 14000), "%s", m.screen().c_str());
  // Up by 8 cents per second.
  double start = m.cycle();
  Module* module = &m;
  m.SetOscillator(INPUT_AUDIO, [module, start]() {
    double seconds = (module->cycle() - start) / kCpuFrequency;
    return 110 * pow(2, module->cv() + seconds * 8 / 1200);
  });
  CHECK(m.WaitForText("moving", 14000), "%s", m.screen().c_str());
  // The highest notes are left out: above 14kHz from 3V.
  m.SetOscillator(INPUT_AUDIO, Vco(&m, 2000, 1));
  CHECK(m.WaitForText("scale ok", 14000), "%s", m.screen().c_str());
  CheckText(&m, "ends", "----");
  // Leaving the two sub-pages stops it: back to the LFO.
  m.Press(BUTTON_CV_OUT);
  double lowest = 10;
  double highest = -10;
  for (int i = 0; i < 100; ++i) {
    m.Run(11);
    lowest = std::min(lowest, m.cv());
    highest = std::max(highest, m.cv());
  }
  CHECK(lowest < -4.5 && highest > 4.5, "%.2fV to %.2fV", lowest, highest);
  CheckHealth(m, "tuner problems");
}

static void TestDrift() {
  Module m(chip, hex_file);
  StartAndWatch(&m);
  GoTo(&m, "DRIFT");
  double cents = 0;
  Module* module = &m;
  m.SetOscillator(INPUT_AUDIO, [module, &cents]() {
    return 110 * pow(2, module->cv() + cents / 1200);
  });
  m.SelectLine("drift");
  m.Click();
  m.Run(3000);
  static const struct {
    double cents;
    double span;
  } steps[] = { { 0, 0 }, { 12.5, 12.5 }, { -7, 19.5 }, { 2, 19.5 } };
  for (int i = 0; i < 4; ++i) {
    cents = steps[i].cents;
    // One measurement per second, of 0.1s.
    m.Run(2600);
    double now = 0;
    double span = 0;
    CHECK(sscanf(m.line(1).substr(1).c_str(), "%lf span%lf", &now, &span) == 2 &&
        fabs(now - steps[i].cents) < 0.25 && fabs(span - steps[i].span) < 0.35,
        "%+.1f: %s", steps[i].cents, m.screen().c_str());
  }
  // 13.4s since the click; the first measurement takes 0.4s.
  int seconds = 0;
  CHECK(sscanf(m.line(0).substr(1).c_str(), "drift 0:%d", &seconds) == 1 ||
      sscanf(m.line(0).substr(1).c_str(), "drift      0:%d", &seconds) == 1, "%s",
      m.screen().c_str());
  CHECK(seconds >= 11 && seconds <= 13, "%s", m.screen().c_str());
  CHECK(fabs(m.cv() - 2) < 0.005, "%.4fV", m.cv());
  m.Click();
  m.Run(100);
  CHECK(m.line(0).find("off") != std::string::npos &&
      m.line(1).find("span") != std::string::npos, "%s", m.screen().c_str());
  CheckHealth(m, "drift");
}

// Gate input ------------------------------------------------------------------

static void TestPulses() {
  static const struct {
    double frequency;
    double duty;
  } signals[] = {
    { 0.8, 0.5 }, { 8, 0.3 }, { 100, 0.5 }, { 1000, 0.1 }
  };
  Module m(chip, hex_file);
  StartAndWatch(&m);
  GoTo(&m, "PULSE");
  for (int i = 0; i < 4; ++i) {
    double frequency = signals[i].frequency;
    double period = 1000 / frequency;
    double length = period * signals[i].duty;
    // Over at least 0.5s.
    double periods = ceil(500 / period);
    double error = kTickMs / (period * periods);
    m.SetOscillator(INPUT_GATE, frequency, signals[i].duty);
    m.Run(std::max(1300.0, 3.2 * period));
    // Each length is a number of samples: their average is better.
    CheckNumber(&m, "freq", frequency, frequency * error + 0.006, "Hz");
    CheckNumber(&m, "duty", signals[i].duty * 100,
        100 * kTickMs / period / sqrt(periods) + 0.1, "%");
    // As times.
    m.SelectLine("duty");
    m.Click();
    m.Turn(-1);
    m.Click();
    m.Run(300);
    CheckNumber(&m, "dur.", length, kTickMs / sqrt(periods) + 0.01, "ms");
    m.SelectLine("freq");
    m.Click();
    m.Turn(-1);
    m.Click();
    m.Run(300);
    std::string text = Read(&m, "per.");
    if (period < 100) {
      CheckNumber(&m, "per.", period, kTickMs + 0.006, "ms");
    } else {
      CheckNumber(&m, "per.", period / 1000, 0.00055, "s");
    }
    m.SelectLine("per.");
    m.Click();
    m.Turn(1);
    m.Click();
    m.SelectLine("dur.");
    m.Click();
    m.Turn(1);
    m.Click();
  }
  // 120 BPM with 1, 4, 8 and 24 pulses per beat.
  static const int dividers[] = { 1, 4, 8, 24 };
  for (int i = 0; i < 4; ++i) {
    m.SelectLine(i ? "bpm" : "freq");
    m.Click();
    m.Turn(1);
    m.Click();
    m.SetOscillator(INPUT_GATE, 2 * dividers[i]);
    m.Run(2200);
    char unit[8];
    sprintf(unit, " @%d", dividers[i]);
    CheckNumber(&m, "bpm", 120, 0.11, unit);
  }
  CheckHealth(m, "pulses");
}

static void TestClockIn() {
  Module m(chip, hex_file);
  StartAndWatch(&m);
  m.SetOscillator(INPUT_GATE, 10);
  GoTo(&m, "CLOCK IN");
  // One period out of two is longer: 100 and 108ms.
  int count = 0;
  m.SetOscillator(INPUT_GATE, [&count]() {
    return 1000.0 / (count++ & 1 ? 108 : 100);
  });
  m.Run(300);
  m.SelectLine("avg.");
  m.Click();
  m.Run(100);
  CHECK(m.line(0).find("RESTARTED") == 0, "%s", m.screen().c_str());
  m.Run(4000);
  CheckNumber(&m, "avg.", 104, 0.2, "ms");
  CheckNumber(&m, "min.", 100, 0.04, "ms");
  CheckNumber(&m, "max.", 108, 0.04, "ms");
  CheckNumber(&m, "jitter", 8, 0.06, "ms");
  // The clock output of the module itself, in BPM.
  m.ConnectInput(INPUT_GATE, OUTPUT_CLOCK);
  GoTo(&m, "PULSE");
  m.SelectLine("freq");
  m.Click();
  m.Turn(4);  // 24 pulses per beat.
  m.Click();
  GoTo(&m, "CLOCK IN");
  m.SelectLine("avg.");
  m.Click();
  m.Run(3000);
  CheckNumber(&m, "avg.", 120, 0.03, "bpm");
  // The clock has a resolution of 0.1ms.
  CheckNumber(&m, "jitter", 0.1, 0.04, "ms");
  CheckHealth(m, "clock in");
}

static void TestDelay() {
  Module m(chip, hex_file);
  StartAndWatch(&m);
  Set(&m, "GATE", "period", "100ms");
  Set(&m, "GATE", "pulse", "5ms");
  GoTo(&m, "DELAY");
  static const double delays[] = { 0, 0.5, 3.7, 60 };
  for (int i = 0; i < 4; ++i) {
    m.ConnectInput(INPUT_GATE, OUTPUT_GATE, delays[i]);
    m.Run(250);
    m.SelectLine("last");
    m.Click();
    m.Run(1500);
    // An edge is seen by the next interrupt.
    static const char* const names[] = { "last", "avg.", "min.", "max." };
    for (int j = 0; j < 4; ++j) {
      CheckNumber(&m, names[j], delays[i] + kTickMs / 2, kTickMs, "ms");
    }
    int missed = -1;
    int total = 0;
    std::string miss = Read(&m, "miss");
    CHECK(sscanf(miss.c_str(), "%d/%d", &missed, &total) == 2 && missed == 0 &&
        total > 12, "%s", miss.c_str());
  }
  // No answer.
  m.SetInput(INPUT_GATE, false);
  m.SelectLine("last");
  m.Click();
  m.Run(2000);
  int missed = 0;
  int total = 0;
  std::string miss = Read(&m, "miss");
  CHECK(sscanf(miss.c_str(), "%d/%d", &missed, &total) == 2 && missed > 15 &&
      missed == total, "%s", miss.c_str());
  CheckText(&m, "avg.", "----");
  CheckHealth(m, "delay");
}

// Cable test ------------------------------------------------------------------

static void TestCables() {
  static const char* const names[] = { "clock", "gate ", "cv   ", "audio" };
  Module m(chip, hex_file);
  StartAndWatch(&m);
  GoTo(&m, "CABLE TEST");
  m.Run(900);
  m.SelectLine("test");
  m.Click();
  CHECK(m.WaitForText("test on", 500), "%s", m.screen().c_str());
  for (int i = 0; i < 4; ++i) {
    for (int j = 0; j < 4; ++j) {
      // Both inputs at the same time.
      m.ConnectInput(INPUT_GATE, static_cast<Output>(i));
      m.ConnectInput(INPUT_AUDIO, static_cast<Output>(j));
      m.Run(350);
      std::string expected = std::string(" G ") + names[i] + " A " + names[j];
      CHECK(m.line(1).substr(1) == expected.substr(1), "%s instead of %s",
          m.line(1).c_str(), expected.c_str());
    }
  }
  CheckText(&m, "gate found", "CGVA");
  CheckText(&m, "aud. found", "CGVA");
  m.SetInput(INPUT_GATE, false);
  m.SetInput(INPUT_AUDIO, false);
  m.Run(400);
  m.SelectLine("test");
  CHECK(m.line(1).find("G ----  A ----") == 1, "%s", m.screen().c_str());
  // Starts again from 0, then 3 interruptions of the gate input.
  m.Click();
  m.Click();
  m.ConnectInput(INPUT_GATE, OUTPUT_GATE);
  m.ConnectInput(INPUT_AUDIO, OUTPUT_AUDIO);
  m.Run(400);
  CHECK(m.line(0).find("g0 a0") != std::string::npos, "%s",
      m.screen().c_str());
  for (int i = 0; i < 3; ++i) {
    m.SetInput(INPUT_GATE, false);
    m.Run(25);
    m.ConnectInput(INPUT_GATE, OUTPUT_GATE);
    m.Run(400);
  }
  CHECK(m.line(0).find("g3 a0") != std::string::npos, "%s",
      m.screen().c_str());
  CHECK(m.line(1).substr(1) == std::string("G gate  A audio"), "%s",
      m.screen().c_str());
  // Leaving the page gives the outputs back: one gate pulse per second.
  m.Press(BUTTON_GATE_OUT);
  m.ClearEdges();
  m.Run(2000);
  CHECK(m.edges(OUTPUT_GATE).size() == 4, "%d",
      int(m.edges(OUTPUT_GATE).size()));
  CheckHealth(m, "cables");
}

// MIDI monitor ----------------------------------------------------------------

static void TestMidiIn() {
  static const struct {
    const char* bytes;
    const char* text;
  } messages[] = {
    { "90 3c 64", " 1 on   C4 100" },
    { "8f 45 00", "16 off  A4" },
    { "90 3d 00", " 1 off C#4" },
    { "a1 3c 05", " 2 pat  C4   5" },
    { "b9 4a 7f", "10 cc   74 127" },
    { "c0 00", " 1 prog 1" },
    { "d2 21", " 3 aft 33" },
    { "e0 00 00", " 1 bend -8192" },
    { "e0 7f 7f", " 1 bend +8191" },
    { "fa", "start" },
    { "fb", "cont." },
    { "fc", "stop" },
    { "f0 00 21 02 f7", "sysex" },
  };
  Module m(chip, hex_file);
  StartAndWatch(&m);
  GoTo(&m, "MIDI IN");
  m.Run(900);
  int size = sizeof(messages) / sizeof(messages[0]);
  for (int i = 0; i < size; ++i) {
    SendMessage(&m, messages[i].bytes);
    // Active sensing and clocks are not shown.
    SendMessage(&m, "fe f8");
    m.Run(250);
    std::string expected = messages[i].text;
    expected.resize(15, ' ');
    CHECK(m.line(1).substr(1) == expected, "%s: %s instead of %s",
        messages[i].bytes, m.line(1).c_str(), expected.c_str());
  }
  // The most recent first.
  m.Turn(-5);
  for (int i = 0; i < 4; ++i) {
    m.Turn(1);
    m.Run(30);
    int row = strchr("#~>", m.line(0)[0]) ? 0 : 1;
    CHECK(m.line(row).find(messages[size - 1 - i].text) == 1, "line %d: %s", i,
        m.screen().c_str());
  }
  m.Turn(-5);
  // 48 clocks for each measurement, from the first one after a pause.
  m.Run(1500);
  static const double tempos[] = { 120, 87.5 };
  for (int i = 0; i < 2; ++i) {
    double start = m.cycle();
    for (int j = 0; j < 110; ++j) {
      m.SendMidi(0xf8);
      double next = start +
          (j + 1) * 60.0 / tempos[i] / 24 * kCpuFrequency;
      m.Run((next - m.cycle()) * 1000 / kCpuFrequency);
    }
    CheckNumber(&m, "midi", tempos[i], 0.25, "bpm");
  }
  m.Run(1300);
  CheckText(&m, "midi", "----");
  CheckHealth(m, "MIDI in");
}

const Test measurement_tests[] = {
  { "frequency", TestFrequency },
  { "busy input", TestBusyInput },
  { "overload", TestOverload },
  { "tuner", TestTuner },
  { "tuner problems", TestTunerProblems },
  { "drift", TestDrift },
  { "pulses", TestPulses },
  { "clock in", TestClockIn },
  { "delay", TestDelay },
  { "cables", TestCables },
  { "MIDI in", TestMidiIn },
  { NULL, NULL }
};
