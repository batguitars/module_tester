// Tests of the user interface in the simulator: all the pages, lines and values,
// editing, cancelling, messages, and the encoder.

#include <stdlib.h>
#include <string.h>

#include "tests/simulator/test.h"

struct Page {
  Button button;
  uint8_t leds;
  const char* title;
  // All the lines from the top, when nothing is connected. '?' matches any
  // character.
  const char* lines;
};

static const Page pages[] = {
  { BUTTON_CLOCK_OUT, 0x01, "CLOCK        1/3",
    ">tempo       120|>resol.  24 ppqn|>divide        1|>swing        50|"
    ">pulse       5ms" },
  { BUTTON_CLOCK_OUT, 0x01, "SETUP        2/3",
    ">midi        off|>chan.       all|>saver      text|>delay     10min|"
    "#reset     click" },
  { BUTTON_CLOCK_OUT, 0x01, "PRESETS      3/3",
    ">slot    1 empty|#load      click|#save      click" },
  { BUTTON_GATE_OUT, 0x02, "GATE         1/3",
    ">period       1s|>pulse       50%|>source   period|>midi        off" },
  { BUTTON_GATE_OUT, 0x02, "PATTERN      2/3",
    ">steps         8|>fills         8|>prob.      100%" },
  { BUTTON_GATE_OUT, 0x02, "BURST        3/3",
    "#fire      click|>burst         1" },
  { BUTTON_CV_OUT, 0x04, "CV           1/3",
    ">mode   triangle|>level        --|>period       1s|>range       *5V|"
    ">glide       off|>midi        off" },
  { BUTTON_CV_OUT, 0x04, "NOTES        2/3",
    ">root         --|>octave       --|>random      off|>step     period" },
  { BUTTON_CV_OUT, 0x04, "CALIBRATE    3/3",
    "#guide  41 unset|>cal pt    0.00V|>trim      0.0mV" },
  { BUTTON_AUDIO_OUT, 0x08, "AUDIO        1/2",
    ">shape      sine|>freq.        C5|>level      100%|>sweep       off|"
    ">midi        off" },
  { BUTTON_AUDIO_OUT, 0x08, "ENVELOPE     2/2",
    ">envel.      off|>attack       --|>decay        --" },
  { BUTTON_AUDIO_IN, 0x10, "FREQUENCY    1/4",
    ">freq     0.00Hz|~note       ----" },
  { BUTTON_AUDIO_IN, 0x10, "TUNER        2/4",
    "#tune off   ----|~----           |~worst      ----|~ends       ----|"
    "~moved      ----" },
  { BUTTON_AUDIO_IN, 0x10, "POINTS       3/4",
    "~0.0V       ----|~0.5V       ----|~1.0V       ----|~1.5V       ----|"
    "~2.0V       ----|~2.5V       ----|~3.0V       ----|~3.5V       ----|"
    "~4.0V       ----" },
  { BUTTON_AUDIO_IN, 0x10, "DRIFT        4/4",
    "#drift       off|~----   span----" },
  { BUTTON_GATE_IN, 0x20, "PULSE        1/5",
    ">freq     0.00Hz|>duty      0.00%" },
  { BUTTON_GATE_IN, 0x20, "CLOCK IN     2/5",
    "#avg.       ----|#jitter     ----|#min.       ----|#max.       ----" },
  { BUTTON_GATE_IN, 0x20, "DELAY        3/5",
    "#last       ----|#miss???????????|#avg.       ----|#min.       ----|"
    "#max.       ----" },
  { BUTTON_GATE_IN, 0x20, "CABLE TEST   4/5",
    "#test off  g0 a0|~G ----  A ---- |~gate found ----|~aud. found ----" },
  { BUTTON_GATE_IN, 0x20, "MIDI IN      5/5", "~midi       ----|~----" },
};

static const int kNumPages = sizeof(pages) / sizeof(pages[0]);

static const char kPulses[] = "1ms,2ms,5ms,10ms,5%,10%,20%,50%";
static const char kPeriods[] = "10ms,20ms,50ms,100ms,200ms,500ms,1s,2s,5s,10s";
static const char kTimes[] =
    "1ms,2ms,5ms,10ms,20ms,50ms,100ms,200ms,500ms,1s,2s,5s";
static const char kPercents[] =
    "0%,5%,10%,15%,20%,25%,30%,35%,40%,45%,50%,55%,60%,65%,70%,75%,80%,85%,90%,"
    "95%,100%";

// All the values of each parameter, or the first and last ones.
static const struct {
  const char* page;
  const char* name;
  const char* values;
} parameters[] = {
  { "CLOCK", "tempo", "10..240" },
  { "CLOCK", "resol.", "1 ppqn,4 ppqn,8 ppqn,24 ppqn" },
  { "CLOCK", "divide", "1..64" },
  { "CLOCK", "swing", "50..75" },
  { "CLOCK", "pulse", kPulses },
  { "SETUP", "midi", "off,on" },
  { "SETUP", "chan.", "all,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16" },
  { "SETUP", "saver", "text,anim.,blank,off" },
  { "SETUP", "delay", "1min,2min,5min,10min,30min,1h" },
  { "GATE", "period", kPeriods },
  { "GATE", "pulse", kPulses },
  { "GATE", "source", "period,cv step,manual" },
  { "GATE", "midi", "off,gate,trigger" },
  { "PATTERN", "steps", "1..32" },
  { "PATTERN", "fills", "0..32" },
  { "PATTERN", "prob.", kPercents },
  { "BURST", "burst", "1..32" },
  { "CV", "mode", "triangle,square,ramp up,ramp dn,sine,1oct arp,2oct arp,"
    "chrm.scl,maj.scl,min.scl,maj.pent,min.pent,c1 note,c3 note,fixed,"
    "harm.min,dorian,blues,whole" },
  { "CV", "level", "-5.00V..+5.00V" },
  { "CV", "period", kPeriods },
  { "CV", "range", "*1V,*2V,*5V,+1V,+2V,+5V" },
  { "CV", "glide", "off,1ms,2ms,5ms,10ms,20ms,50ms,100ms,200ms,500ms,1s,2s,5s" },
  { "CV", "midi", "off,note,velocity,ptchbend,modwheel,scale" },
  { "NOTES", "root", "C,C#,D,D#,E,F,F#,G,G#,A,A#,B" },
  { "NOTES", "octave", "1,2,3,4" },
  { "NOTES", "random", "off,on" },
  { "NOTES", "step", "period,gate in" },
  { "CALIBRATE", "cal pt", "-5.00V..+5.00V" },
  { "CALIBRATE", "trim", "-381.0mV..+381.0mV" },
  { "AUDIO", "shape", "saw,square,triangle,sine,noise" },
  { "AUDIO", "freq.", "10Hz..C8" },
  { "AUDIO", "level", kPercents },
  { "AUDIO", "sweep", "off,1s,2s,5s,10s" },
  { "AUDIO", "midi", "off,note,gate,on" },
  { "ENVELOPE", "envel.", "off,gate,trigger,att/dec" },
  { "ENVELOPE", "attack", kTimes },
  { "ENVELOPE", "decay", kTimes },
};

// Helpers ---------------------------------------------------------------------

void Start(Module* m) {
  m->Run(3100);
  CHECK(m->line(0) == ">tempo       120", "%s", m->screen().c_str());
}

static int SelectedRow(const Module& m) {
  return strchr(">#~", m.line(0)[0]) ? 0 : 1;
}

static std::string Value(const std::string& line) {
  size_t start = line.find_first_not_of(" >", 7);
  return start == std::string::npos ? "" : line.substr(start);
}

static bool Matches(const std::string& text, const std::string& pattern) {
  for (size_t i = 0; i < pattern.size(); ++i) {
    if (i >= text.size() || (pattern[i] != '?' && pattern[i] != text[i])) {
      return false;
    }
  }
  return true;
}

static std::vector<std::string> Split(const std::string& text, char separator) {
  std::vector<std::string> parts(1);
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == separator) {
      parts.push_back("");
    } else {
      parts.back() += text[i];
    }
  }
  return parts;
}

void GoTo(Module* m, const std::string& title) {
  for (int i = 0; i < kNumPages; ++i) {
    if (!title.compare(0, title.size(), pages[i].title, title.size()) &&
        pages[i].title[title.size()] == ' ') {
      for (int j = 0; j < 6; ++j) {
        m->Press(pages[i].button);
        if (m->line(0) == pages[i].title) {
          return;
        }
      }
    }
  }
  CHECK(false, "no page %s: %s", title.c_str(), m->screen().c_str());
}

// Pages -----------------------------------------------------------------------

static void TestPages() {
  Module m(chip, hex_file);
  Start(&m);
  for (int i = 0; i < kNumPages; ++i) {
    const Page& page = pages[i];
    // The first page is already shown.
    if (i) {
      m.Press(page.button);
      CHECK(m.line(0) == page.title, "%s instead of %s", m.screen().c_str(),
          page.title);
      CHECK(m.leds() == page.leds, "%s: %02x", page.title, m.leds());
      m.Run(1200);
    }
    std::vector<std::string> lines = Split(page.lines, '|');
    for (size_t j = 0; j < lines.size(); ++j) {
      int row = SelectedRow(m);
      CHECK(Matches(m.line(row), lines[j]), "%s: %s instead of %s", page.title,
          m.line(row).c_str(), lines[j].c_str());
      // The arrows on the other row: more lines above or below.
      int top = j - row;
      bool above = top > 0;
      bool below = top + 2 < int(lines.size());
      char arrow = above ? (below ? '=' : '^') : (below ? '_' : ' ');
      if (i != kNumPages - 1) {
        CHECK(m.line(1 - row)[0] == arrow, "%s, line %d: %s", page.title,
            int(j), m.screen().c_str());
      }
      m.Turn(1);
      m.Run(30);
    }
    // After the last line.
    std::string screen = m.screen();
    if (i != kNumPages - 1 && !strstr(page.title, "DELAY")) {
      m.Turn(1);
      m.Run(30);
      CHECK(m.screen() == screen, "%s: %s", page.title, m.screen().c_str());
    }
  }
  // After the last sub-page, the first one.
  for (int i = 1; i < kNumPages; ++i) {
    if (strstr(pages[i].title, " 1/")) {
      GoTo(&m, std::string(pages[i - 1].title, 12).substr(
          0, std::string(pages[i - 1].title, 12).find_last_not_of(' ') + 1));
      m.Press(pages[i - 1].button);
      CHECK(m.line(0).find(" 1/") != std::string::npos, "%s",
          m.screen().c_str());
    }
  }
  CheckHealth(m, "pages");
}

static void TestPageMemory() {
  Module m(chip, hex_file);
  Start(&m);
  GoTo(&m, "NOTES");
  m.Run(900);
  m.Turn(2);
  m.Run(30);
  std::string screen = m.screen();
  CHECK(screen.find(">random") != std::string::npos, "%s", screen.c_str());
  m.Press(BUTTON_GATE_IN);
  m.Press(BUTTON_CV_OUT);
  CHECK(m.line(0) == "NOTES        2/3", "%s", m.screen().c_str());
  m.Run(900);
  CHECK(m.screen() == screen, "%s", m.screen().c_str());
  // The title is shown for 0.7s; a click or a turn hides it.
  m.Press(BUTTON_GATE_OUT);
  m.Run(450);
  CHECK(m.line(0) == "GATE         1/3", "%s", m.screen().c_str());
  m.Run(250);
  CHECK(m.line(0) == ">period       1s", "%s", m.screen().c_str());
  m.Press(BUTTON_GATE_OUT);
  m.Turn(1);
  m.Run(30);
  CHECK(m.line(0)[0] == '_' && m.line(1)[0] == '>', "%s", m.screen().c_str());
  // A button which is held only counts once. So does the encoder switch.
  m.Press(BUTTON_CLOCK_OUT, 2000);
  CHECK(m.line(0) == ">tempo       120", "%s", m.screen().c_str());
  m.SetSwitch(true);
  m.Run(2000);
  CHECK(m.line(0) == " tempo      >120", "%s", m.screen().c_str());
  std::string held = m.screen();
  m.SetSwitch(false);
  m.Run(100);
  CHECK(m.screen() == held, "%s", m.screen().c_str());
  CheckHealth(m, "page memory");
}

// Editing ---------------------------------------------------------------------

static void TestParameters() {
  Module m(chip, hex_file);
  Start(&m);
  std::string page;
  for (size_t i = 0; i < sizeof(parameters) / sizeof(parameters[0]); ++i) {
    const char* name = parameters[i].name;
    if (page != parameters[i].page) {
      page = parameters[i].page;
      GoTo(&m, page);
    }
    int row = m.SelectLine(name);
    CHECK(row >= 0, "%s %s", page.c_str(), name);
    if (row < 0) {
      continue;
    }
    std::string before = m.line(row);
    m.Click();
    CHECK(m.line(row).find('>') != std::string::npos && m.line(row)[0] != '>',
        "%s is not edited", m.line(row).c_str());
    std::string values = parameters[i].values;
    size_t dots = values.find("..");
    if (dots != std::string::npos) {
      // Quickly, to both ends. The trim has 2033 values.
      int steps = strcmp(name, "trim") ? 70 : 270;
      m.Turn(-steps, 16);
      m.Run(60);
      CHECK(Value(m.line(row)) == values.substr(0, dots), "%s %s: %s",
          page.c_str(), name, m.line(row).c_str());
      m.Turn(steps, 16);
      m.Run(60);
      CHECK(Value(m.line(row)) == values.substr(dots + 2), "%s %s: %s",
          page.c_str(), name, m.line(row).c_str());
    } else {
      std::vector<std::string> expected = Split(values, ',');
      m.Turn(-int(expected.size()));
      for (size_t j = 0; j <= expected.size(); ++j) {
        // The last value twice: it stops there.
        std::string value = expected[j < expected.size() ? j : j - 1];
        CHECK(Value(m.line(row)) == value, "%s %s: %s instead of %s",
            page.c_str(), name, m.line(row).c_str(), value.c_str());
        m.Turn(1);
      }
    }
    // The button of the same page cancels.
    for (int j = 0; j < kNumPages; ++j) {
      if (Split(pages[j].title, ' ')[0] == page) {
        m.Press(pages[j].button);
        break;
      }
    }
    CHECK(m.line(0) == "CANCELLED       ", "%s", m.screen().c_str());
    m.Run(900);
    CHECK(m.line(row) == before, "%s instead of %s", m.line(row).c_str(),
        before.c_str());
  }
  // Nothing to save: only the page and the calibration can be written.
  m.WaitUntilSaved();
  for (int i = 0; i < 384; ++i) {
    CHECK(m.eeprom()[i] == 0xff, "address %d: %02x", i, m.eeprom()[i]);
  }
  CheckHealth(m, "parameters");
}

static void TestKeepEdit() {
  Module m(chip, hex_file);
  Start(&m);
  // The button of another page keeps the value.
  m.Click();
  m.Turn(3);
  m.Press(BUTTON_GATE_OUT);
  CHECK(m.line(0) == "GATE         1/3", "%s", m.screen().c_str());
  m.Press(BUTTON_CLOCK_OUT);
  m.Run(900);
  CHECK(m.line(0) == ">tempo       123", "%s", m.screen().c_str());
  // Unused lines show a value when they are edited.
  GoTo(&m, "CV");
  int row = m.SelectLine("level");
  m.Click();
  CHECK(Value(m.line(row)) == "0.00V", "%s", m.line(row).c_str());
  m.Click();
  CHECK(Value(m.line(row)) == "--", "%s", m.line(row).c_str());
  // "sure?" is cancelled by a turn.
  GoTo(&m, "SETUP");
  row = m.SelectLine("reset");
  m.Click();
  CHECK(m.line(row) == "#reset     sure?", "%s", m.line(row).c_str());
  m.Turn(1);
  m.Run(30);
  CHECK(m.screen().find("#reset     click") != std::string::npos, "%s",
      m.screen().c_str());
  GoTo(&m, "CLOCK");
  m.Run(900);
  CHECK(m.line(0) == ">tempo       123", "%s", m.screen().c_str());
  CheckHealth(m, "kept edit");
}

static void TestMeasurementUnits() {
  // Pages with a unit instead of a value, without a signal.
  static const struct {
    const char* page;
    int line;
  } lines[] = { { "FREQUENCY", 0 }, { "PULSE", 0 }, { "PULSE", 1 } };
  Module m(chip, hex_file);
  Start(&m);
  for (int i = 0; i < 3; ++i) {
    GoTo(&m, lines[i].page);
    m.Run(900);
    m.Turn(-3);
    m.Turn(lines[i].line);
    m.Run(300);
    std::string before = m.line(lines[i].line);
    m.Click();
    m.Turn(-8);
    m.Turn(1);
    m.Run(300);
    std::string second = m.line(lines[i].line);
    m.Turn(-1);
    m.Run(300);
    std::string first = m.line(lines[i].line);
    CHECK(first != second, "%s", first.c_str());
    m.Turn(1);
    m.Press(lines[i].page[0] == 'F' ? BUTTON_AUDIO_IN : BUTTON_GATE_IN);
    m.Run(1200);
    CHECK(m.line(lines[i].line) == before, "%s instead of %s",
        m.line(lines[i].line).c_str(), before.c_str());
  }
  CheckHealth(m, "measurement units");
}

// Encoder ---------------------------------------------------------------------

static void TestEncoder() {
  Module m(chip, hex_file);
  Start(&m);
  m.Click();
  // 1 step, then 3 when it is turned fast, and 8 when it is very fast, after
  // two short intervals.
  static const struct {
    int increment;
    double interval;
    int result;
  } turns[] = {
    { 10, 55, 130 }, { -10, 55, 120 },
    { 10, 40, 146 }, { -10, 40, 120 },
    { 10, 20, 186 }, { -10, 20, 120 },
  };
  for (int i = 0; i < 6; ++i) {
    m.Run(1200);
    m.Turn(turns[i].increment, turns[i].interval);
    m.Run(60);
    CHECK(atoi(Value(m.line(0)).c_str()) == turns[i].result,
        "%d steps every %.0fms: %s instead of %d", turns[i].increment,
        turns[i].interval, m.line(0).c_str(), turns[i].result);
  }
  m.Click();
  // Short ranges are not accelerated, and no step is lost.
  m.SelectLine("swing");
  m.Click();
  m.Run(1200);
  m.Turn(20, 10);
  m.Run(60);
  CHECK(m.screen().find("swing       >70") != std::string::npos, "%s",
      m.screen().c_str());
  m.Click();

  // Each contact bounces for 1ms.
  m.SelectLine("tempo");
  m.Click();
  srand(2);
  int expected = 120;
  for (int i = 0; i < 40; ++i) {
    int increment = i % 20 < 10 ? 1 : -1;
    int contacts[2] = { increment > 0 ? 2 : 1, increment > 0 ? 1 : 2 };
    for (int j = 0; j < 4; ++j) {
      for (int k = 0; k < 5; ++k) {
        m.SetEncoder(contacts[j & 1], rand() & 1);
        m.Run(0.2);
      }
      m.SetEncoder(contacts[j & 1], j < 2);
      m.Run(3);
    }
    m.Run(60);
    expected += increment;
    CHECK(atoi(Value(m.line(0)).c_str()) == expected, "%s instead of %d",
        m.line(0).c_str(), expected);
  }
  CheckHealth(m, "encoder");
}

// Anything --------------------------------------------------------------------

static void TestRandomActions() {
  Module m(chip, hex_file);
  Start(&m);
  WatchBuffers(&m);
  srand(3);
  std::string actions;
  for (int i = 0; i < 600; ++i) {
    int action = rand() % 10;
    if (action < 3) {
      int button = rand() % 6;
      actions += "ABCDEF"[button];
      m.Press(static_cast<Button>(button), 20 + rand() % 30);
    } else if (action < 6) {
      actions += 'c';
      m.Click();
    } else {
      int increment = rand() % 13 - 6;
      actions += increment < 0 ? '-' : '+';
      m.Turn(increment, 8 + rand() % 50);
    }
    if (m.num_resets() || m.num_missed_interrupts() || m.num_underruns() ||
        m.num_spi_errors() || m.num_eeprom_errors() ||
        m.screen().find_first_not_of(" |") == std::string::npos) {
      CHECK(false, "after %d actions, %s: %d empty buffers, %s", i + 1,
          actions.substr(actions.size() < 20 ? 0 : actions.size() - 20).c_str(),
          m.num_underruns(), m.screen().c_str());
      break;
    }
  }
  printf("  lowest buffer levels: audio %d/127, CV %d/31\n",
      m.TakeLowestLevel(0), m.TakeLowestLevel(1));
  CheckHealth(m, "random actions");
  m.WaitUntilSaved();
  // What was saved is valid.
  Module restarted(chip, hex_file, m.eeprom());
  restarted.Run(3100);
  CHECK(restarted.screen().find_first_not_of(" |") != std::string::npos,
      "blank");
  CheckHealth(restarted, "restart after random actions");
}

// Screensaver ----------------------------------------------------------------

static const double kScreensaverDelayMs = 10 * 60 * 1000;

// The last button or encoder event was this long ago.
static void SetIdleTime(Module* m, double ms) {
  uint32_t now = m->ReadRam32(Symbol("_ZN6avrlib19timer0_millisecondsE"));
  m->WriteRam32(Symbol("_ZN13module_tester2Ui11input_time_E"),
      now - uint32_t(ms));
}

static bool IsScreensaver(const Module& m, const std::string& mode) {
  std::string screen = m.screen();
  if (mode == "blank") {
    return screen == std::string(16, ' ') + "|" + std::string(16, ' ');
  }
  if (mode == "text") {
    // On one line, and the other one is empty.
    for (int row = 0; row < 2; ++row) {
      std::string line = m.line(row);
      size_t start = line.find("Forestcaver");
      if (m.line(row ^ 1) == std::string(16, ' ') &&
          start != std::string::npos &&
          line == std::string(start, ' ') + "Forestcaver" +
              std::string(16 - 11 - start, ' ')) {
        return true;
      }
    }
    return false;
  }
  // A wave over both lines: one character in each column.
  for (int i = 0; i < 16; ++i) {
    char top = m.line(0)[i];
    char bottom = m.line(1)[i];
    if ((top == ' ') == (bottom == ' ') ||
        !strchr("_-'", top == ' ' ? bottom : top)) {
      return false;
    }
  }
  return true;
}

static void TestScreensaver() {
  Module m(chip, hex_file);
  Start(&m);
  WatchBuffers(&m);
  // Text, the default: not before the delay.
  SetIdleTime(&m, kScreensaverDelayMs - 1000);
  m.Run(500);
  CHECK(m.line(0) == ">tempo       120", "%s", m.screen().c_str());
  m.Run(1000);
  CHECK(IsScreensaver(m, "text"), "%s", m.screen().c_str());
  // It moves.
  std::string screen = m.screen();
  m.Run(1000);
  CHECK(IsScreensaver(m, "text") && m.screen() != screen, "%s",
      m.screen().c_str());
  for (int i = 0; i < 25; ++i) {
    m.Run(1000);
    CHECK(IsScreensaver(m, "text"), "%d: %s", i, m.screen().c_str());
  }
  // The encoder only ends it: the selected line is the same.
  m.Turn(1);
  m.Run(100);
  CHECK(m.line(0) == ">tempo       120", "%s", m.screen().c_str());
  CHECK(m.line(1) == "_resol.  24 ppqn", "%s", m.screen().c_str());
  // The delay starts again.
  SetIdleTime(&m, kScreensaverDelayMs - 2000);
  m.Run(1000);
  CHECK(m.line(0) == ">tempo       120", "%s", m.screen().c_str());
  m.Run(1500);
  CHECK(IsScreensaver(m, "text"), "%s", m.screen().c_str());
  // A button too: the page is the same.
  m.Press(BUTTON_GATE_OUT);
  m.Run(100);
  CHECK(m.line(0) == ">tempo       120", "%s", m.screen().c_str());
  CHECK(m.leds() == 0x01, "%02x", m.leds());

  CheckHealth(m, "before animation");
  // Animation.
  Set(&m, "SETUP", "saver", "anim.");
  SetIdleTime(&m, kScreensaverDelayMs);
  m.Run(500);
  CHECK(IsScreensaver(m, "anim."), "%s", m.screen().c_str());
  screen = m.screen();
  m.Run(400);
  CHECK(IsScreensaver(m, "anim.") && m.screen() != screen, "%s",
      m.screen().c_str());
  printf("  %s\n", m.screen().c_str());
  m.Click();
  m.Run(100);
  CHECK(m.screen().find(">saver     anim.") != std::string::npos, "%s",
      m.screen().c_str());

  CheckHealth(m, "before blank");
  // Blank.
  CHECK(m.SetLine("saver", "blank"), "%s", m.screen().c_str());
  SetIdleTime(&m, kScreensaverDelayMs);
  m.Run(1500);
  CHECK(IsScreensaver(m, "blank"), "%s", m.screen().c_str());
  m.Turn(-1);
  m.Run(100);
  CHECK(m.screen().find(">saver     blank") != std::string::npos, "%s",
      m.screen().c_str());

  CheckHealth(m, "before off");
  // Off.
  CHECK(m.SetLine("saver", "off"), "%s", m.screen().c_str());
  SetIdleTime(&m, kScreensaverDelayMs);
  m.Run(1500);
  CHECK(m.screen().find(">saver       off") != std::string::npos, "%s",
      m.screen().c_str());
  int row = m.SelectLine("delay");
  CHECK(row >= 0 && m.line(row) == ">delay        --", "%s",
      m.screen().c_str());

  // Other delays: the shortest and the longest.
  CHECK(m.SetLine("saver", "text"), "%s", m.screen().c_str());
  CHECK(m.SetLine("delay", "1min"), "%s", m.screen().c_str());
  SetIdleTime(&m, 60000 - 1000);
  m.Run(500);
  CHECK(!IsScreensaver(m, "text"), "%s", m.screen().c_str());
  m.Run(1000);
  CHECK(IsScreensaver(m, "text"), "%s", m.screen().c_str());
  m.Turn(1);
  CHECK(m.SetLine("delay", "1h"), "%s", m.screen().c_str());
  SetIdleTime(&m, kScreensaverDelayMs);
  m.Run(1500);
  CHECK(!IsScreensaver(m, "text"), "%s", m.screen().c_str());
  SetIdleTime(&m, 3600000 - 1000);
  m.Run(500);
  CHECK(!IsScreensaver(m, "text"), "%s", m.screen().c_str());
  m.Run(1000);
  CHECK(IsScreensaver(m, "text"), "%s", m.screen().c_str());
  m.Turn(1);
  CHECK(m.SetLine("delay", "10min"), "%s", m.screen().c_str());

  CheckHealth(m, "before never on the measurement pages");
  // Never on the measurement pages, nor while a value is edited.
  CHECK(m.SetLine("saver", "text"), "%s", m.screen().c_str());
  GoTo(&m, "FREQUENCY");
  SetIdleTime(&m, kScreensaverDelayMs);
  m.Run(1500);
  CHECK(m.line(0) == ">freq     0.00Hz", "%s", m.screen().c_str());
  GoTo(&m, "CLOCK");
  m.Run(800);
  m.Click();
  SetIdleTime(&m, kScreensaverDelayMs);
  m.Run(1500);
  CHECK(m.line(0) == " tempo      >120", "%s", m.screen().c_str());
  m.Click();
  SetIdleTime(&m, kScreensaverDelayMs);
  m.Run(1500);
  CHECK(IsScreensaver(m, "text"), "%s", m.screen().c_str());
  CheckHealth(m, "screensaver");
}

const Test interface_tests[] = {
  { "pages", TestPages },
  { "page memory", TestPageMemory },
  { "parameters", TestParameters },
  { "kept edit", TestKeepEdit },
  { "measurement units", TestMeasurementUnits },
  { "encoder turns", TestEncoder },
  { "random actions", TestRandomActions },
  { "screensaver", TestScreensaver },
  { NULL, NULL }
};
