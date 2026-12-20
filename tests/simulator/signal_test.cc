// Tests of the outputs in the simulator: clock, gate, CV, audio, envelopes, and
// their control by MIDI and by the gate input.

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

#include "tests/simulator/test.h"

static const double kCyclesPerMs = kCpuFrequency / 1000;
// Between two CV samples, which are also the steps of the clock and gate.
static const double kCvSampleMs = 4 * 510 / kCyclesPerMs;
static const double kAudioRate = kCpuFrequency / 510.0;

static const char* const kPulses[] = {
  "1ms", "2ms", "5ms", "10ms", "5%", "10%", "20%", "50%"
};
static const double kPulseMs[] = { 1, 2, 5, 10, 0, 0, 0, 0 };
static const double kPulseRatio[] = { 0, 0, 0, 0, 0.05, 0.1, 0.2, 0.5 };

// Helpers ---------------------------------------------------------------------

struct Pulse {
  double time;  // All in ms.
  double length;
};

// The complete pulses of the clock or gate output.
static std::vector<Pulse> Pulses(const Module& m, Output output) {
  const std::vector<Edge>& edges = m.edges(output);
  std::vector<Pulse> pulses;
  for (size_t i = 0; i + 1 < edges.size(); ++i) {
    if (edges[i].high) {
      Pulse pulse = { edges[i].cycle / kCyclesPerMs,
          (edges[i + 1].cycle - edges[i].cycle) / kCyclesPerMs };
      pulses.push_back(pulse);
    }
  }
  return pulses;
}

static std::vector<Pulse> RecordPulses(Module* m, Output output, double ms) {
  // What is already in the buffers.
  m->Run(10);
  m->ClearEdges();
  m->ClearDacWords();
  m->Run(ms);
  return Pulses(*m, output);
}

// Checks the average period, and that no period is wrong.
static void CheckPeriod(const std::vector<Pulse>& pulses, double period,
                        const char* when) {
  CHECK(pulses.size() >= 2, "%s: %d pulses", when, int(pulses.size()));
  if (pulses.size() < 2) {
    return;
  }
  double average = (pulses.back().time - pulses[0].time) / (pulses.size() - 1);
  CHECK(fabs(average - period) <
      1.1 * kCvSampleMs / (pulses.size() - 1) + period * 1e-4,
      "%s: %.4fms instead of %.4fms", when, average, period);
  for (size_t i = 1; i < pulses.size(); ++i) {
    double interval = pulses[i].time - pulses[i - 1].time;
    CHECK(fabs(interval - period) < 1.2 * kCvSampleMs,
        "%s: period %d: %.3fms instead of %.3fms", when, int(i), interval,
        period);
  }
}

static void CheckLength(const std::vector<Pulse>& pulses, int index,
                        double period, const char* when) {
  double length = kPulseMs[index] ? kPulseMs[index] :
      period * kPulseRatio[index];
  for (size_t i = 0; i < pulses.size(); ++i) {
    CHECK(fabs(pulses[i].length - length) < 1.2 * kCvSampleMs,
        "%s: %.3fms instead of %.3fms", when, pulses[i].length, length);
  }
}

struct CvSample {
  double time;
  double volts;
};

static std::vector<CvSample> CvSamples(const Module& m) {
  std::vector<CvSample> samples;
  const std::vector<DacWord>& words = m.dac_words();
  for (size_t i = 0; i < words.size(); ++i) {
    if (words[i].is_cv()) {
      CvSample sample = { words[i].cycle / kCyclesPerMs,
          (2048 - words[i].code()) * 0.003 };
      samples.push_back(sample);
    }
  }
  return samples;
}

static std::vector<CvSample> RecordCv(Module* m, double ms) {
  m->Run(10);
  m->ClearEdges();
  m->ClearDacWords();
  m->Run(ms);
  return CvSamples(*m);
}

// The voltages which are held, with the start of each, and their average (a
// voltage which is held alternates between two codes).
static std::vector<CvSample> Steps(const std::vector<CvSample>& samples) {
  std::vector<CvSample> steps;
  double sum = 0;
  int count = 0;
  for (size_t i = 0; i < samples.size(); ++i) {
    if (!count || fabs(samples[i].volts - sum / count) > 0.015) {
      steps.push_back(samples[i]);
      sum = 0;
      count = 0;
    }
    sum += samples[i].volts;
    ++count;
    steps.back().volts = sum / count;
  }
  return steps;
}

static void CheckCv(Module* m, double volts, const char* when) {
  double measured = m->MeasureCv(DacModel(), 30) / 1000;
  CHECK(fabs(measured - volts) < 0.0015, "%s: %.4fV instead of %.4fV", when,
      measured, volts);
}

// In DAC codes from the center: up to 2048.
static std::vector<double> RecordAudio(Module* m, double ms) {
  m->Run(10);
  m->ClearDacWords();
  m->Run(ms);
  std::vector<double> samples;
  for (size_t i = 0; i < m->dac_words().size(); ++i) {
    if (!m->dac_words()[i].is_cv()) {
      samples.push_back(2048.0 - m->dac_words()[i].code());
    }
  }
  return samples;
}

static double Peak(const std::vector<double>& samples) {
  double peak = 0;
  for (size_t i = 0; i < samples.size(); ++i) {
    peak = std::max(peak, fabs(samples[i]));
  }
  return peak;
}

// From the first to the last rising edge through 0, interpolated.
static double AudioFrequency(const std::vector<double>& samples) {
  double first = -1;
  double last = -1;
  int count = 0;
  bool armed = false;
  for (size_t i = 1; i < samples.size(); ++i) {
    armed |= samples[i - 1] < -200;
    if (armed && samples[i - 1] < 0 && samples[i] >= 0) {
      armed = false;
      last = i - samples[i] / (samples[i] - samples[i - 1]);
      first = count++ ? first : last;
    }
  }
  return count > 1 ? (count - 1) * kAudioRate / (last - first) : 0;
}

// Amplitude of a component.
static double Component(const std::vector<double>& samples, double frequency) {
  double re = 0;
  double im = 0;
  double total = 0;
  for (size_t i = 0; i < samples.size(); ++i) {
    double window = 0.5 - 0.5 * cos(2 * M_PI * i / samples.size());
    re += window * samples[i] * cos(2 * M_PI * frequency * i / kAudioRate);
    im += window * samples[i] * sin(2 * M_PI * frequency * i / kAudioRate);
    total += window;
  }
  return 2 * sqrt(re * re + im * im) / total;
}

static void StartAndWatch(Module* m) {
  Start(m);
  WatchBuffers(m);
}

// Clock -----------------------------------------------------------------------

static void TestClock() {
  Module m(chip, hex_file);
  StartAndWatch(&m);
  char when[64];
  static const struct {
    const char* tempo;
    const char* resolution;
    const char* divide;
  } settings[] = {
    { "120", "24 ppqn", "1" },
    { "10", "24 ppqn", "1" },
    { "39", "24 ppqn", "1" },
    { "40", "24 ppqn", "1" },
    { "133", "8 ppqn", "1" },
    { "240", "24 ppqn", "1" },
    { "240", "8 ppqn", "1" },
    { "240", "4 ppqn", "1" },
    { "240", "1 ppqn", "1" },
    { "240", "24 ppqn", "3" },
    { "240", "24 ppqn", "64" },
  };
  Set(&m, "CLOCK", "pulse", "1ms");
  for (size_t i = 0; i < sizeof(settings) / sizeof(settings[0]); ++i) {
    Set(&m, "CLOCK", "tempo", settings[i].tempo);
    Set(&m, "CLOCK", "resol.", settings[i].resolution);
    Set(&m, "CLOCK", "divide", settings[i].divide);
    sprintf(when, "%s BPM, %s, / %s", settings[i].tempo, settings[i].resolution,
        settings[i].divide);
    double period = 60000.0 / atof(settings[i].tempo) /
        atof(settings[i].resolution) * atof(settings[i].divide);
    std::vector<Pulse> pulses =
        RecordPulses(&m, OUTPUT_CLOCK, std::max(500.0, 3.2 * period));
    CheckPeriod(pulses, period, when);
    CheckLength(pulses, 0, period, when);
  }
  // 62.5ms.
  Set(&m, "CLOCK", "resol.", "4 ppqn");
  Set(&m, "CLOCK", "divide", "1");
  for (int i = 0; i < 8; ++i) {
    Set(&m, "CLOCK", "pulse", kPulses[i]);
    CheckLength(RecordPulses(&m, OUTPUT_CLOCK, 250), i, 62.5, kPulses[i]);
  }
  static const int swings[] = { 50, 66, 75 };
  for (int i = 0; i < 3; ++i) {
    sprintf(when, "%d", swings[i]);
    Set(&m, "CLOCK", "swing", when);
    std::vector<Pulse> pulses = RecordPulses(&m, OUTPUT_CLOCK, 1000);
    CHECK(pulses.size() >= 14, "%d", int(pulses.size()));
    for (size_t j = 2; j < pulses.size(); ++j) {
      double pair = pulses[j].time - pulses[j - 2].time;
      double a = pulses[j].time - pulses[j - 1].time;
      double longest = std::max(a, pair - a) / pair * 100;
      // One more sample, since the two halves are not rounded in the same way.
      CHECK(fabs(pair - 125) < 2.2 * kCvSampleMs, "swing %d: %.3fms", swings[i],
          pair);
      CHECK(fabs(longest - swings[i]) < 0.2, "swing %d: %.2f%%", swings[i],
          longest);
      // One out of two.
      CHECK(swings[i] == 50 || (a < 62.5) !=
          (pulses[j - 1].time - pulses[j - 2].time < 62.5), "swing %d",
          swings[i]);
    }
  }
  // Swing does not change the tempo, even by a fraction of a sample per pulse.
  Set(&m, "CLOCK", "tempo", "240");
  Set(&m, "CLOCK", "resol.", "24 ppqn");
  Set(&m, "CLOCK", "pulse", "1ms");
  for (int swing = 50; swing <= 75; swing += 5) {
    sprintf(when, "%d", swing);
    Set(&m, "CLOCK", "swing", when);
    std::vector<Pulse> pulses = RecordPulses(&m, OUTPUT_CLOCK, 10000);
    int pairs = (pulses.size() - 1) / 2;
    CHECK(pairs > 470, "%d", pairs);
    double pair = (pulses[2 * pairs].time - pulses[0].time) / pairs;
    double error = 100 * (2 * 60000.0 / 240 / 24 / pair - 1);
    printf("  swing %d: tempo %+.4f%%\n", swing, error);
    CHECK(fabs(error) < 0.005, "swing %d: tempo %+.4f%%", swing, error);
  }
  CheckHealth(m, "clock");
}

static void TestMidiClock() {
  Module m(chip, hex_file);
  StartAndWatch(&m);
  Set(&m, "SETUP", "midi", "on");
  CHECK(RecordPulses(&m, OUTPUT_CLOCK, 300).empty(), "without MIDI clock");
  static const struct {
    const char* resolution;
    const char* divide;
    int clocks;  // MIDI clocks for each pulse.
  } settings[] = {
    { "24 ppqn", "1", 1 }, { "8 ppqn", "1", 3 }, { "4 ppqn", "1", 6 },
    { "4 ppqn", "2", 12 }, { "1 ppqn", "1", 24 }
  };
  for (size_t i = 0; i < sizeof(settings) / sizeof(settings[0]); ++i) {
    int clocks = settings[i].clocks;
    Set(&m, "CLOCK", "resol.", settings[i].resolution);
    Set(&m, "CLOCK", "divide", settings[i].divide);
    // Some clocks before start, so that the counters are not at 0.
    for (int j = 0; j < 5; ++j) {
      m.SendMidi(0xf8);
      m.Run(10);
    }
    SendMessage(&m, "fa");
    m.Run(10);
    m.ClearEdges();
    std::vector<double> expected;
    for (int j = 0; j < 49; ++j) {
      if (j % clocks == 0) {
        expected.push_back(m.cycle() / kCyclesPerMs);
      }
      m.SendMidi(0xf8);
      m.Run(10);
    }
    std::vector<Pulse> pulses = Pulses(m, OUTPUT_CLOCK);
    CHECK(pulses.size() == expected.size(), "%s / %s: %d instead of %d",
        settings[i].resolution, settings[i].divide, int(pulses.size()),
        int(expected.size()));
    for (size_t j = 0; j < std::min(pulses.size(), expected.size()); ++j) {
      // Not through the buffer: the byte, and one or two interrupts.
      double delay = pulses[j].time - expected[j];
      CHECK(delay > 0 && delay < 1, "%s / %s, pulse %d: %.3fms",
          settings[i].resolution, settings[i].divide, int(j), delay);
      CHECK(fabs(pulses[j].length - 5) < 1.2 * kCvSampleMs, "%.3fms",
          pulses[j].length);
    }
  }
  CheckHealth(m, "MIDI clock");
}

// Gate ------------------------------------------------------------------------

// Both have the same periods.
static void TestPeriods() {
  static const struct {
    const char* name;
    double ms;
  } periods[] = {
    { "10ms", 10 }, { "20ms", 20 }, { "50ms", 50 }, { "100ms", 100 },
    { "200ms", 200 }, { "500ms", 500 }, { "1s", 1000 }, { "2s", 2000 },
    { "5s", 5000 }, { "10s", 10000 }
  };
  Module m(chip, hex_file);
  StartAndWatch(&m);
  Set(&m, "CV", "mode", "square");
  for (size_t i = 0; i < sizeof(periods) / sizeof(periods[0]); ++i) {
    double period = periods[i].ms;
    Set(&m, "CV", "period", periods[i].name);
    Set(&m, "GATE", "period", periods[i].name);
    // Enough for two edges of the longest ones: they are high half of the time.
    std::vector<CvSample> steps = Steps(RecordCv(&m,
        period > 1000 ? period * 1.55 : std::max(period * 3.2, 200.0)));
    std::vector<Pulse> pulses = Pulses(m, OUTPUT_GATE);
    if (period <= 1000) {
      CheckPeriod(pulses, period, periods[i].name);
    }
    const std::vector<Edge>& edges = m.edges(OUTPUT_GATE);
    CHECK(edges.size() >= 2, "%s: %d", periods[i].name, int(edges.size()));
    for (size_t j = 1; j < edges.size(); ++j) {
      double half = (edges[j].cycle - edges[j - 1].cycle) / kCyclesPerMs;
      CHECK(fabs(half - period / 2) < 1.2 * kCvSampleMs + period * 1e-4,
          "gate %s: %.3fms", periods[i].name, half);
    }
    CHECK(steps.size() >= 3, "%s: %d", periods[i].name, int(steps.size()));
    for (size_t j = 2; j < steps.size(); ++j) {
      double half = steps[j].time - steps[j - 1].time;
      CHECK(fabs(half - period / 2) < 1.2 * kCvSampleMs + period * 1e-4,
          "CV %s: %.3fms", periods[i].name, half);
    }
  }
  Set(&m, "GATE", "period", "100ms");
  for (int i = 0; i < 8; ++i) {
    Set(&m, "GATE", "pulse", kPulses[i]);
    std::vector<Pulse> pulses = RecordPulses(&m, OUTPUT_GATE, 350);
    CheckPeriod(pulses, 100, kPulses[i]);
    CheckLength(pulses, i, 100, kPulses[i]);
  }
  CheckHealth(m, "periods");
}

static void TestGatePattern() {
  Module m(chip, hex_file);
  StartAndWatch(&m);
  Set(&m, "GATE", "period", "10ms");
  Set(&m, "GATE", "pulse", "1ms");
  static const struct {
    const char* steps;
    const char* fills;
    const char* pattern;
  } patterns[] = {
    { "8", "3", "10010010" },
    { "8", "5", "10101101" },
    { "16", "5", "1000100100100100" },
    { "5", "2", "10010" },
    { "5", "0", "00000" },
    { "5", "9", "11111" },
  };
  for (size_t i = 0; i < sizeof(patterns) / sizeof(patterns[0]); ++i) {
    Set(&m, "PATTERN", "steps", patterns[i].steps);
    Set(&m, "PATTERN", "fills", patterns[i].fills);
    std::string pattern = patterns[i].pattern;
    int size = pattern.size();
    std::vector<Pulse> pulses =
        RecordPulses(&m, OUTPUT_GATE, size * 30 + 5);
    if (pattern.find('1') == std::string::npos) {
      CHECK(pulses.empty(), "%s: %d pulses", pattern.c_str(),
          int(pulses.size()));
      continue;
    }
    CHECK(!pulses.empty(), "%s", pattern.c_str());
    if (pulses.empty()) {
      continue;
    }
    std::string played(3 * size + 2, '0');
    for (size_t j = 0; j < pulses.size(); ++j) {
      double position = (pulses[j].time - pulses[0].time) / 10;
      CHECK(fabs(position - floor(position + 0.5)) < 0.05, "%s: %.3f",
          pattern.c_str(), position);
      played[int(position + 0.5)] = '1';
    }
    // From any step of the pattern.
    played.resize(2 * size);
    CHECK((pattern + pattern + pattern).find(played) != std::string::npos,
        "%s: %s", pattern.c_str(), played.c_str());
  }
  // The same numbers on each run.
  static const struct {
    const char* name;
    int minimum;
    int maximum;
  } probabilities[] = {
    { "0%", 0, 0 }, { "25%", 35, 65 }, { "75%", 135, 165 }, { "100%", 199, 201 }
  };
  Set(&m, "PATTERN", "fills", "5");
  for (int i = 0; i < 4; ++i) {
    Set(&m, "PATTERN", "prob.", probabilities[i].name);
    int count = RecordPulses(&m, OUTPUT_GATE, 2000).size();
    printf("  probability %s: %d/200 pulses\n", probabilities[i].name, count);
    CHECK(count >= probabilities[i].minimum &&
        count <= probabilities[i].maximum, "%s: %d", probabilities[i].name,
        count);
  }
  CheckHealth(m, "gate pattern");
}

static void TestBurst() {
  Module m(chip, hex_file);
  StartAndWatch(&m);
  Set(&m, "GATE", "period", "50ms");
  Set(&m, "GATE", "pulse", "10%");
  Set(&m, "GATE", "source", "manual");
  CHECK(RecordPulses(&m, OUTPUT_GATE, 300).empty(), "manual");
  static const int counts[] = { 1, 5, 32 };
  for (int i = 0; i < 3; ++i) {
    char value[8];
    sprintf(value, "%d", counts[i]);
    Set(&m, "BURST", "burst", value);
    CHECK(m.SelectLine("fire") >= 0, "%s", m.screen().c_str());
    m.ClearEdges();
    m.Click();
    m.Run(counts[i] * 50 + 200);
    std::vector<Pulse> pulses = Pulses(m, OUTPUT_GATE);
    CHECK(int(pulses.size()) == counts[i], "%d instead of %d",
        int(pulses.size()), counts[i]);
    if (pulses.size() > 1) {
      CheckPeriod(pulses, 50, "burst");
    }
    CheckLength(pulses, 5, 50, "burst");
  }
  CheckHealth(m, "burst");
}

static void TestMidiGate() {
  Module m(chip, hex_file);
  StartAndWatch(&m);
  Set(&m, "GATE", "pulse", "10ms");
  Set(&m, "GATE", "midi", "gate");
  m.ClearEdges();
  SendMessage(&m, "90 3c 64");
  m.Run(50);
  SendMessage(&m, "90 40 64");
  m.Run(50);
  SendMessage(&m, "80 3c 00");
  m.Run(50);
  SendMessage(&m, "90 40 00");  // Also a note off.
  m.Run(50);
  std::vector<Pulse> pulses = Pulses(m, OUTPUT_GATE);
  CHECK(pulses.size() == 1 && fabs(pulses[0].length - 153) < 3, "%d, %.2fms",
      int(pulses.size()), pulses.empty() ? 0 : pulses[0].length);
  // All notes off, and all sound off.
  for (int i = 0; i < 2; ++i) {
    SendMessage(&m, "90 3c 64 40 64");  // Running status.
    m.Run(50);
    m.ClearEdges();
    SendMessage(&m, i ? "b0 78 00" : "b0 7b 00");
    m.Run(50);
    CHECK(m.edges(OUTPUT_GATE).size() == 1 && !m.edges(OUTPUT_GATE)[0].high,
        "%d", int(m.edges(OUTPUT_GATE).size()));
  }
  Set(&m, "GATE", "midi", "trigger");
  m.ClearEdges();
  double start = m.cycle() / kCyclesPerMs;
  for (int i = 0; i < 4; ++i) {
    SendMessage(&m, "90 3c 64");
    m.Run(30);
  }
  pulses = Pulses(m, OUTPUT_GATE);
  CHECK(pulses.size() == 4, "%d", int(pulses.size()));
  CheckLength(pulses, 3, 0, "MIDI trigger");
  for (size_t i = 0; i < pulses.size(); ++i) {
    // Three bytes, the main loop and the buffer.
    double delay = pulses[i].time - start - i * (30 + 3 * 0.32);
    CHECK(delay > 0 && delay < 8, "%.3fms", delay);
  }
  // Only the selected channel.
  Set(&m, "SETUP", "chan.", "3");
  m.ClearEdges();
  SendMessage(&m, "90 3c 64 93 3c 64");
  m.Run(50);
  CHECK(m.edges(OUTPUT_GATE).empty(), "other channels");
  SendMessage(&m, "92 3c 64");
  m.Run(50);
  CHECK(Pulses(m, OUTPUT_GATE).size() == 1, "channel 3");
  CheckHealth(m, "MIDI gate");
}

// CV --------------------------------------------------------------------------

// From 0 to 1.
static double LfoShape(int shape, double phase) {
  phase -= floor(phase);
  switch (shape) {
    case 0:
      return phase < 0.5 ? 2 * phase : 2 - 2 * phase;
    case 1:
      return phase < 0.5 ? 0 : 1;
    case 2:
      return phase;
    case 3:
      return 1 - phase;
    default:
      return 0.5 + 0.5 * sin(2 * M_PI * phase);
  }
}

static void TestLfos() {
  static const char* const shapes[] = {
    "triangle", "square", "ramp up", "ramp dn", "sine"
  };
  // The first character is a custom one of the display.
  static const struct {
    const char* name;
    double minimum;
    double maximum;
  } ranges[] = {
    { "*1V", -1, 1 }, { "*2V", -2, 2 }, { "*5V", -5, 5 },
    { "+1V", 0, 1 }, { "+2V", 0, 2 }, { "+5V", 0, 5 }
  };
  Module m(chip, hex_file);
  StartAndWatch(&m);
  Set(&m, "CV", "period", "200ms");
  for (int i = 0; i < 5; ++i) {
    Set(&m, "CV", "mode", shapes[i]);
    for (int j = 0; j < 6; ++j) {
      // All the ranges for one shape, and then one for each.
      if (i != 0 && j != (i + 1) % 6) {
        continue;
      }
      Set(&m, "CV", "range", ranges[j].name);
      std::vector<CvSample> samples = RecordCv(&m, 400);
      double span = ranges[j].maximum - ranges[j].minimum;
      // The start of the LFO is not known. Up to 2 samples out of 100 can be
      // wrong, on the edges of the shape.
      double best = 1e9;
      for (int k = 0; k < 2000; ++k) {
        std::vector<double> errors;
        for (size_t l = 0; l < samples.size(); l += 7) {
          errors.push_back(fabs(samples[l].volts - ranges[j].minimum - span *
              LfoShape(i, (samples[l].time - samples[0].time) / 200 + k * 5e-4)));
        }
        std::sort(errors.begin(), errors.end());
        best = std::min(best, errors[errors.size() * 98 / 100]);
      }
      // One step of the DAC, and one sample of the fastest slope.
      double tolerance = 0.0035 + span * 0.0025;
      CHECK(best < tolerance, "%s, %s: %.4fV", shapes[i], ranges[j].name, best);
      double lowest = 1e9;
      double highest = -1e9;
      for (size_t k = 0; k < samples.size(); ++k) {
        lowest = std::min(lowest, samples[k].volts);
        highest = std::max(highest, samples[k].volts);
      }
      CHECK(fabs(lowest - ranges[j].minimum) < 0.004 + span * 0.001 &&
          fabs(highest - ranges[j].maximum) < 0.004 + span * 0.001,
          "%s, %s: %.4fV to %.4fV", shapes[i], ranges[j].name, lowest, highest);
    }
  }
  // Random voltages: a new one for each period.
  Set(&m, "CV", "range", "+5V");
  Set(&m, "CV", "period", "20ms");
  Set(&m, "CV", "mode", "ramp up");
  Set(&m, "NOTES", "random", "on");
  std::vector<CvSample> steps = Steps(RecordCv(&m, 2000));
  CHECK(steps.size() >= 97 && steps.size() <= 102, "%d", int(steps.size()));
  double sum = 0;
  for (size_t i = 0; i < steps.size(); ++i) {
    CHECK(steps[i].volts > -0.002 && steps[i].volts < 5.002, "%.4fV",
        steps[i].volts);
    sum += steps[i].volts;
  }
  CHECK(fabs(sum / steps.size() - 2.5) < 0.6, "%.3fV", sum / steps.size());
  // Sample and hold of the LFO by the gate input.
  Set(&m, "NOTES", "random", "off");
  Set(&m, "NOTES", "step", "gate in");
  CHECK(Steps(RecordCv(&m, 300)).size() == 1, "without gate");
  m.SetOscillator(INPUT_GATE, 23);
  steps = Steps(RecordCv(&m, 1000));
  CHECK(steps.size() >= 20 && steps.size() <= 25, "%d", int(steps.size()));
  CheckHealth(m, "LFOs");
}

struct Scale {
  const char* name;
  std::vector<int> notes;  // Of one octave.
  bool arpeggio;
};

static void CheckScale(Module* m, const Scale& scale, int root, int octaves) {
  std::vector<double> expected;
  for (int octave = 0; octave < (scale.arpeggio ? 1 : octaves); ++octave) {
    for (size_t i = 0; i < scale.notes.size(); ++i) {
      expected.push_back(1 + (root + 12 * octave + scale.notes[i]) / 12.0);
    }
  }
  if (!scale.arpeggio) {
    expected.push_back(1 + root / 12.0 + octaves);
  }
  size_t size = expected.size();
  std::vector<CvSample> steps = Steps(RecordCv(m, 1600));
  // Without the first and last ones, which are not complete.
  CHECK(steps.size() >= size + 2, "%s: %d steps", scale.name,
      int(steps.size()));
  if (steps.size() < size + 2) {
    return;
  }
  steps.pop_back();
  steps.erase(steps.begin());
  size_t start = 0;
  while (start < size && fabs(steps[0].volts - expected[start]) > 0.0015) {
    ++start;
  }
  CHECK(start < size, "%s: %.4fV", scale.name, steps[0].volts);
  for (size_t i = 0; i < steps.size(); ++i) {
    double volts = expected[(start + i) % size];
    CHECK(fabs(steps[i].volts - volts) < 0.0015, "%s, root %d, %d octaves, "
        "step %d: %.4fV instead of %.4fV", scale.name, root, octaves,
        int((start + i) % size), steps[i].volts, volts);
    if (i) {
      double length = steps[i].time - steps[i - 1].time;
      CHECK(fabs(length - 1000.0 / size) < 1.2 * kCvSampleMs, "%s: %.3fms",
          scale.name, length);
    }
  }
}

static void TestScales() {
  static const Scale scales[] = {
    { "1oct arp", { 12, 0 }, true },
    { "2oct arp", { 24, 0 }, true },
    { "chrm.scl", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }, false },
    { "maj.scl", { 0, 2, 4, 5, 7, 9, 11 }, false },
    { "min.scl", { 0, 2, 3, 5, 7, 8, 10 }, false },
    { "maj.pent", { 0, 2, 4, 7, 9 }, false },
    { "min.pent", { 0, 3, 5, 7, 10 }, false },
    { "harm.min", { 0, 2, 3, 5, 7, 8, 11 }, false },
    { "dorian", { 0, 2, 3, 5, 7, 9, 10 }, false },
    { "blues", { 0, 3, 5, 6, 7, 10 }, false },
    { "whole", { 0, 2, 4, 6, 8, 10 }, false },
  };
  Module m(chip, hex_file);
  StartAndWatch(&m);
  Set(&m, "CV", "mode", "1oct arp");
  Set(&m, "NOTES", "root", "D#");
  Set(&m, "NOTES", "octave", "2");
  // Each step of the CV sends a gate.
  Set(&m, "GATE", "source", "cv step");
  Set(&m, "GATE", "pulse", "1ms");
  for (size_t i = 0; i < sizeof(scales) / sizeof(scales[0]); ++i) {
    Set(&m, "CV", "mode", scales[i].name);
    CheckScale(&m, scales[i], 3, 2);
    std::vector<CvSample> steps = Steps(CvSamples(m));
    std::vector<Pulse> pulses = Pulses(m, OUTPUT_GATE);
    int num_found = 0;
    for (size_t j = 1; j < steps.size(); ++j) {
      for (size_t k = 0; k < pulses.size(); ++k) {
        num_found += fabs(pulses[k].time - steps[j].time) < 1.5 * kCvSampleMs;
      }
    }
    // The last pulse can be incomplete.
    CHECK(abs(int(pulses.size()) - int(steps.size()) + 1) <= 1 &&
        num_found >= int(steps.size()) - 2, "%s: %d pulses, %d in time, %d steps",
        scales[i].name, int(pulses.size()), num_found, int(steps.size()) - 1);
  }
  Set(&m, "NOTES", "root", "B");
  Set(&m, "NOTES", "octave", "4");
  Set(&m, "CV", "mode", "maj.scl");
  CheckScale(&m, scales[3], 11, 4);
  // Notes of the scale in a random order.
  Set(&m, "NOTES", "root", "C");
  Set(&m, "NOTES", "octave", "1");
  Set(&m, "NOTES", "random", "on");
  std::vector<CvSample> steps = Steps(RecordCv(&m, 3000));
  int seen = 0;
  for (size_t i = 0; i < steps.size(); ++i) {
    int note = floor((steps[i].volts - 1) * 12 + 0.5);
    CHECK(fabs(steps[i].volts - 1 - note / 12.0) < 0.002 && note >= 0 &&
        note <= 12, "%.4fV", steps[i].volts);
    seen |= 1 << note;
  }
  CHECK(!(seen & ~0x1ab5) && __builtin_popcount(seen) >= 6, "%04x", seen);
  // The next note for each pulse on the gate input.
  Set(&m, "NOTES", "random", "off");
  Set(&m, "NOTES", "step", "gate in");
  double previous = m.MeasureCv(DacModel()) / 1000;
  for (int i = 0; i < 10; ++i) {
    m.ClearDacWords();
    double start = m.cycle() / kCyclesPerMs;
    m.SetInput(INPUT_GATE, true);
    m.Run(20);
    m.SetInput(INPUT_GATE, false);
    m.Run(40);
    steps = Steps(CvSamples(m));
    CHECK(steps.size() == 2, "gate in: %d steps", int(steps.size()));
    if (steps.size() == 2) {
      // Through the buffer of the CV.
      CHECK(steps[1].time - start < 6, "%.3fms", steps[1].time - start);
      double change = (steps[1].volts - previous) * 12;
      CHECK(fabs(change - 1) < 0.05 || fabs(change - 2) < 0.05 ||
          fabs(change + 12) < 0.05, "%.3f semitones", change);
      previous = steps[1].volts;
    }
  }
  // The fastest notes: limited to 1200 per second.
  Set(&m, "NOTES", "step", "period");
  Set(&m, "NOTES", "octave", "4");
  Set(&m, "CV", "mode", "chrm.scl");
  Set(&m, "CV", "period", "10ms");
  int count = Steps(RecordCv(&m, 1000)).size();
  CHECK(count > 1150 && count < 1210, "%d notes", count);
  CheckHealth(m, "scales");
}

static void TestMidiCv() {
  Module m(chip, hex_file);
  StartAndWatch(&m);
  char when[64];
  Set(&m, "CV", "midi", "note");
  static const int notes[] = { 0, 24, 36, 37, 61, 96 };
  for (size_t i = 0; i < sizeof(notes) / sizeof(notes[0]); ++i) {
    sprintf(when, "90 %02x 64", notes[i]);
    SendMessage(&m, when);
    CheckCv(&m, (notes[i] - 36) / 12.0, when);
  }
  // The last one which is still held, then no change after the last one.
  SendMessage(&m, "80 60 00");
  CheckCv(&m, (61 - 36) / 12.0, "released");
  SendMessage(&m, "b0 7b 00");
  CheckCv(&m, (61 - 36) / 12.0, "all released");

  Set(&m, "CV", "midi", "scale");
  Set(&m, "CV", "mode", "maj.scl");
  Set(&m, "NOTES", "root", "D");
  // D major: C# D E F# G A B.
  static const int quantized[][2] = {
    { 60, 59 }, { 61, 61 }, { 62, 62 }, { 63, 62 }, { 64, 64 }, { 65, 64 },
    { 66, 66 }, { 68, 67 }, { 70, 69 }, { 72, 71 }, { 0, -1 }
  };
  for (size_t i = 0; i < sizeof(quantized) / sizeof(quantized[0]); ++i) {
    sprintf(when, "90 %02x 64", quantized[i][0]);
    SendMessage(&m, when);
    CheckCv(&m, (quantized[i][1] - 36) / 12.0, when);
  }
  SendMessage(&m, "b0 7b 00");

  Set(&m, "CV", "midi", "velocity");
  Set(&m, "CV", "range", "+5V");
  CheckCv(&m, 0, "no note");
  SendMessage(&m, "90 3c 7f");
  CheckCv(&m, 5 * 127 / 128.0, "velocity 127");
  SendMessage(&m, "90 3e 40");
  CheckCv(&m, 2.5, "velocity 64");
  Set(&m, "CV", "midi", "modwheel");
  Set(&m, "CV", "range", "*2V");
  CheckCv(&m, -2, "wheel 0");
  SendMessage(&m, "b0 01 40");
  CheckCv(&m, 0, "wheel 64");
  SendMessage(&m, "b0 02 00");
  CheckCv(&m, 0, "another controller");
  Set(&m, "CV", "midi", "ptchbend");
  CheckCv(&m, 0, "no bend");
  SendMessage(&m, "e0 7f 7f");
  CheckCv(&m, 2, "bend up");
  SendMessage(&m, "e0 00 20");
  CheckCv(&m, -1, "bend down");
  // Clocks inside a message.
  SendMessage(&m, "e0 f8 00 f8 60");
  CheckCv(&m, 1, "bend with clocks");
  SendMessage(&m, "b0 79 00");
  CheckCv(&m, 0, "reset controllers");
  CheckHealth(m, "MIDI CV");
}

static void TestGlide() {
  static const struct {
    const char* name;
    double ms;
  } glides[] = {
    { "1ms", 1 }, { "2ms", 2 }, { "5ms", 5 }, { "10ms", 10 }, { "20ms", 20 },
    { "50ms", 50 }, { "100ms", 100 }, { "200ms", 200 }, { "500ms", 500 },
    { "1s", 1000 }, { "2s", 2000 }, { "5s", 5000 }
  };
  Module m(chip, hex_file);
  StartAndWatch(&m);
  Set(&m, "CV", "midi", "note");
  SendMessage(&m, "90 24 64");
  m.Run(20);
  CheckCv(&m, 0, "start");
  // Up by 4V, then down.
  bool up = true;
  for (size_t i = 0; i < sizeof(glides) / sizeof(glides[0]); ++i) {
    Set(&m, "CV", "glide", glides[i].name);
    // The longest ones in one direction only.
    for (int j = glides[i].ms > 1000; j < 2; ++j, up = !up) {
      m.Run(10);
      m.ClearDacWords();
      SendMessage(&m, up ? "90 54 64" : "90 24 64");
      m.Run(glides[i].ms * 3.5 + 20);
      std::vector<CvSample> samples = CvSamples(m);
      size_t first = 0;
      while (first < samples.size() &&
          fabs(samples[first].volts - samples[0].volts) < 0.005) {
        ++first;
      }
      double target = up ? 4 : 0;
      double start = up ? 0 : 4;
      size_t k = first;
      double previous = start;
      while (k < samples.size() &&
          fabs(samples[k].volts - start) < 0.95 * 4) {
        // No step back, except for the two codes of a voltage.
        CHECK((samples[k].volts - previous) * (up ? 1 : -1) > -0.0035,
            "%s: %.4fV after %.4fV", glides[i].name, samples[k].volts, previous);
        previous = samples[k].volts;
        ++k;
      }
      double time = k < samples.size() ?
          samples[k].time - samples[first].time : 0;
      printf("  glide %s %s: %.2fms\n", glides[i].name, up ? "up" : "down",
          time);
      CHECK(fabs(time - glides[i].ms) < 0.05 * glides[i].ms + 1.7, "%s: %.2fms",
          glides[i].name, time);
      CheckCv(&m, target, glides[i].name);
    }
  }
  CheckHealth(m, "glide");
}

// Audio -----------------------------------------------------------------------

static void TestAudio() {
  // Levels of the harmonics 2 to 4.
  static const struct {
    const char* name;
    double harmonics[3];
  } shapes[] = {
    { "sine", { 0, 0, 0 } },
    { "triangle", { 0, 1 / 9.0, 0 } },
    { "square", { 0, 1 / 3.0, 0 } },
    { "saw", { 1 / 2.0, 1 / 3.0, 1 / 4.0 } },
  };
  Module m(chip, hex_file);
  StartAndWatch(&m);
  Set(&m, "AUDIO", "freq.", "100Hz");
  for (int i = 0; i < 4; ++i) {
    Set(&m, "AUDIO", "shape", shapes[i].name);
    std::vector<double> samples = RecordAudio(&m, 500);
    double frequency = AudioFrequency(samples);
    CHECK(fabs(frequency - 100) < 0.02, "%s: %.3fHz", shapes[i].name, frequency);
    double fundamental = Component(samples, 100);
    for (int j = 0; j < 3; ++j) {
      double level = Component(samples, 100 * (j + 2)) / fundamental;
      CHECK(fabs(level - shapes[i].harmonics[j]) < 0.03, "%s, harmonic %d: %.3f",
          shapes[i].name, j + 2, level);
    }
    double peak = Peak(samples);
    printf("  %-8s: %.3fHz, peak %.0f/2048, fundamental %.0f\n", shapes[i].name,
        frequency, peak, fundamental);
    CHECK(peak > 1500 && peak <= 2048, "%s: %.0f", shapes[i].name, peak);
  }
  // Level.
  Set(&m, "AUDIO", "shape", "sine");
  double full = Component(RecordAudio(&m, 200), 100);
  static const int levels[] = { 0, 5, 50, 95 };
  for (int i = 0; i < 4; ++i) {
    char value[8];
    sprintf(value, "%d%%", levels[i]);
    Set(&m, "AUDIO", "level", value);
    std::vector<double> samples = RecordAudio(&m, 200);
    double ratio = Component(samples, 100) / full;
    CHECK(fabs(ratio - levels[i] / 100.0) < 0.004, "%s: %.4f", value, ratio);
    CHECK(levels[i] || Peak(samples) <= 1, "%.0f", Peak(samples));
  }
  Set(&m, "AUDIO", "level", "100%");
  static const struct {
    const char* name;
    double frequency;
  } frequencies[] = {
    { "10Hz", 10 }, { "1.0kHz", 1000 }, { "5.0kHz", 5000 }
  };
  for (int i = 0; i < 3; ++i) {
    Set(&m, "AUDIO", "freq.", frequencies[i].name);
    double frequency = AudioFrequency(RecordAudio(&m, 500));
    CHECK(fabs(frequency / frequencies[i].frequency - 1) < 3e-4, "%s: %.3fHz",
        frequencies[i].name, frequency);
  }
  // Noise: no offset, and no relation between the samples.
  Set(&m, "AUDIO", "shape", "noise");
  std::vector<double> samples = RecordAudio(&m, 1000);
  double sum = 0;
  double squares = 0;
  double products = 0;
  for (size_t i = 1; i < samples.size(); ++i) {
    sum += samples[i];
    squares += samples[i] * samples[i];
    products += samples[i] * samples[i - 1];
  }
  printf("  noise   : average %.2f, RMS %.1f, peak %.0f\n",
      sum / samples.size(), sqrt(squares / samples.size()), Peak(samples));
  CHECK(fabs(sum / samples.size()) < 5, "%.2f", sum / samples.size());
  CHECK(Peak(samples) > 200, "%.0f", Peak(samples));
  CHECK(fabs(products / squares) < 0.03, "%.4f", products / squares);
  // Sweep from 20Hz to 10kHz, logarithmic.
  Set(&m, "AUDIO", "shape", "sine");
  Set(&m, "AUDIO", "sweep", "1s");
  samples = RecordAudio(&m, 2100);
  std::vector<double> times;
  std::vector<double> values;
  double last = -1;
  for (size_t i = 1; i < samples.size(); ++i) {
    if (samples[i - 1] < 0 && samples[i] >= 0) {
      double time = i - samples[i] / (samples[i] - samples[i - 1]);
      if (last >= 0) {
        times.push_back((time + last) / 2 / kAudioRate);
        values.push_back(kAudioRate / (time - last));
      }
      last = time;
    }
  }
  std::vector<double> starts;
  for (size_t i = 1; i < values.size(); ++i) {
    if (values[i] < values[i - 1] / 20) {
      starts.push_back(times[i - 1]);
    }
  }
  CHECK(starts.size() == 2 && fabs(starts[1] - starts[0] - 1) < 0.03,
      "%d sweeps, %.3fs", int(starts.size()),
      starts.size() == 2 ? starts[1] - starts[0] : 0);
  for (size_t i = 0; starts.size() == 2 && i < times.size(); ++i) {
    double position = times[i] - starts[0];
    if (position > 0.1 && position < 0.97) {
      double expected = 20 * pow(500, position);
      CHECK(fabs(values[i] / expected - 1) < 0.1, "%.3fs: %.1fHz instead of "
          "%.1fHz", position, values[i], expected);
    }
  }
  CheckHealth(m, "audio");
}

static void TestMidiAudio() {
  Module m(chip, hex_file);
  StartAndWatch(&m);
  Set(&m, "AUDIO", "midi", "note");
  static const int notes[] = { 45, 60, 69, 81, 108 };
  for (size_t i = 0; i < sizeof(notes) / sizeof(notes[0]); ++i) {
    char message[16];
    sprintf(message, "90 %02x 64", notes[i]);
    SendMessage(&m, message);
    double frequency = AudioFrequency(RecordAudio(&m, 300));
    double expected = 440 * pow(2, (notes[i] - 69) / 12.0);
    CHECK(fabs(frequency / expected - 1) < 5e-4, "note %d: %.3fHz instead of "
        "%.3fHz", notes[i], frequency, expected);
  }
  SendMessage(&m, "b0 7b 00");
  CHECK(Peak(RecordAudio(&m, 50)) > 1500, "note: always on");
  for (int i = 0; i < 2; ++i) {
    Set(&m, "AUDIO", "midi", i ? "on" : "gate");
    CHECK(Peak(RecordAudio(&m, 50)) <= 1, "no note");
    SendMessage(&m, "90 51 64");
    std::vector<double> samples = RecordAudio(&m, 100);
    // "gate" doesn't change the pitch: C5.
    double frequency = AudioFrequency(samples);
    CHECK(fabs(frequency - (i ? 880 : 523.25)) < 1 && Peak(samples) > 1900,
        "%.2fHz, %.0f", frequency, Peak(samples));
    SendMessage(&m, "80 51 00");
    CHECK(Peak(RecordAudio(&m, 50)) <= 1, "note off");
  }
  CheckHealth(m, "MIDI audio");
}

// Highest level in each 4ms, which is more than one period of 1kHz.
static std::vector<double> Envelope(const std::vector<double>& samples) {
  std::vector<double> levels;
  for (size_t i = 0; i + 157 <= samples.size(); i += 157) {
    double peak = 0;
    for (int j = 0; j < 157; ++j) {
      peak = std::max(peak, fabs(samples[i + j]));
    }
    levels.push_back(peak / 2047);
  }
  return levels;
}

static void TestEnvelopes() {
  static const double kStep = 157 / kAudioRate * 1000;
  Module m(chip, hex_file);
  StartAndWatch(&m);
  Set(&m, "AUDIO", "freq.", "1.0kHz");
  Set(&m, "ENVELOPE", "envel.", "gate");
  CHECK(Peak(RecordAudio(&m, 50)) <= 1, "gate low");
  m.SetInput(INPUT_GATE, true);
  CHECK(Peak(RecordAudio(&m, 50)) > 2000, "gate high");
  m.SetInput(INPUT_GATE, false);
  CHECK(Peak(RecordAudio(&m, 50)) <= 1, "gate low again");

  // Decay in 418ms: (1 - x)^4.
  Set(&m, "ENVELOPE", "envel.", "trigger");
  m.Run(500);
  CHECK(Peak(RecordAudio(&m, 50)) <= 1, "no trigger");
  m.SetInput(INPUT_GATE, true);
  std::vector<double> levels = Envelope(RecordAudio(&m, 500));
  m.SetInput(INPUT_GATE, false);
  for (size_t i = 0; i < levels.size(); ++i) {
    // The recording starts after 10ms, of which 3ms are in the buffer.
    double x = std::min(1.0, (i * kStep + 8) / 418);
    CHECK(fabs(levels[i] - pow(1 - x, 4)) < 0.03, "trigger, %.0fms: %.3f",
        i * kStep, levels[i]);
  }
  CHECK(levels.back() < 0.001, "%.4f", levels.back());

  Set(&m, "ENVELOPE", "envel.", "att/dec");
  Set(&m, "ENVELOPE", "attack", "100ms");
  Set(&m, "ENVELOPE", "decay", "200ms");
  for (int midi = 0; midi < 2; ++midi) {
    if (midi) {
      Set(&m, "AUDIO", "midi", "gate");
    }
    CHECK(Peak(RecordAudio(&m, 50)) <= 1, "no trigger");
    if (midi) {
      SendMessage(&m, "90 3c 64");
    } else {
      m.SetInput(INPUT_GATE, true);
    }
    levels = Envelope(RecordAudio(&m, 400));
    if (midi) {
      SendMessage(&m, "80 3c 64");
    } else {
      m.SetInput(INPUT_GATE, false);
    }
    size_t top = std::max_element(levels.begin(), levels.end()) -
        levels.begin();
    double peak_time = top * kStep + 8;
    CHECK(levels[top] > 0.96 && fabs(peak_time - 100) < 8, "%.3f after %.0fms",
        levels[top], peak_time);
    // Half of the linear attack, then half of the decay: 1/16.
    double half_attack = levels[int(42 / kStep)];
    double half_decay = levels[int(192 / kStep)];
    CHECK(fabs(half_attack - 0.5) < 0.06, "attack: %.3f", half_attack);
    CHECK(fabs(half_decay - 0.0625) < 0.02, "decay: %.3f", half_decay);
    CHECK(levels[int(310 / kStep)] < 0.001, "end: %.4f",
        levels[int(310 / kStep)]);
  }
  CheckHealth(m, "envelopes");
}

const Test signal_tests[] = {
  { "clock", TestClock },
  { "MIDI clock", TestMidiClock },
  { "periods", TestPeriods },
  { "gate pattern", TestGatePattern },
  { "burst", TestBurst },
  { "MIDI gate", TestMidiGate },
  { "LFOs", TestLfos },
  { "scales", TestScales },
  { "MIDI CV", TestMidiCv },
  { "glide", TestGlide },
  { "audio", TestAudio },
  { "MIDI audio", TestMidiAudio },
  { "envelopes", TestEnvelopes },
  { NULL, NULL }
};
