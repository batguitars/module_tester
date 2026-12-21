// The module in the simulator, on the screen of the terminal: the LCD, the
// LEDs and the outputs, with the buttons and the encoder on the keyboard.
//
// screen <atmega644 or atmega644p> <.hex file> [addresses of the symbols, from
//     avr-nm] [EEPROM file, read at the start and written at the end]
//
// Keys: 1 to 6 the page buttons, left and right arrows (or a, d) turn the
// encoder, Enter or space clicks, z jumps 1 hour without any action (for the
// screensaver, needs the symbols), q quits.

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/time.h>
#include <termios.h>
#include <unistd.h>

#include <map>
#include <string>
#include <vector>

#include "tests/simulator/module.h"

static const double kSliceMs = 10;
static const double kDrawIntervalMs = 33;
// The longest delay of the screensaver.
static const uint32_t kIdleJumpMs = 60UL * 60 * 1000;

static struct termios saved_termios;
static volatile sig_atomic_t quit = 0;

static void RestoreTerminal() {
  // Cursor visible again, and back to the normal screen.
  printf("\033[?25h\033[?1049l");
  fflush(stdout);
  tcsetattr(STDIN_FILENO, TCSANOW, &saved_termios);
}

static void OnSignal(int) {
  quit = 1;
}

static void SetUpTerminal() {
  tcgetattr(STDIN_FILENO, &saved_termios);
  struct termios raw = saved_termios;
  raw.c_lflag &= ~(ICANON | ECHO);
  raw.c_cc[VMIN] = 0;
  raw.c_cc[VTIME] = 0;
  tcsetattr(STDIN_FILENO, TCSANOW, &raw);
  atexit(RestoreTerminal);
  signal(SIGINT, OnSignal);
  signal(SIGTERM, OnSignal);
  // Alternate screen, cursor hidden.
  printf("\033[?1049h\033[?25l\033[2J");
}

static double NowMs() {
  struct timeval tv;
  gettimeofday(&tv, NULL);
  return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;
}

static std::map<std::string, uint16_t> LoadSymbols(const char* file_name) {
  std::map<std::string, uint16_t> symbols;
  FILE* file = fopen(file_name, "r");
  char line[1024];
  while (file && fgets(line, sizeof(line), file)) {
    unsigned address;
    char type;
    char name[1000];
    if (sscanf(line, "%x %c %999s", &address, &type, name) == 3) {
      symbols[name] = address & 0xffff;
    }
  }
  if (file) {
    fclose(file);
  }
  return symbols;
}

static std::vector<uint8_t> LoadEeprom(const char* file_name) {
  std::vector<uint8_t> eeprom;
  FILE* file = fopen(file_name, "rb");
  if (file) {
    uint8_t buffer[2048];
    size_t size = fread(buffer, 1, sizeof(buffer), file);
    eeprom.assign(buffer, buffer + size);
    fclose(file);
  }
  return eeprom;
}

static void SaveEeprom(const char* file_name, const std::vector<uint8_t>& eeprom) {
  FILE* file = fopen(file_name, "wb");
  if (file) {
    fwrite(eeprom.data(), 1, eeprom.size(), file);
    fclose(file);
  }
}

// A character of the LCD, in UTF-8. The custom characters of the firmware
// (module_tester/resources/characters.py) are 1 to 7.
static std::string LcdCharacter(uint8_t c) {
  static const char* const custom[] = {
    " ", "\u00b1", "\u2191", "\u2193", "\u21d5", "\u25b6", "\u25b7", "\u22ee"
  };
  if (c < 8) {
    return custom[c];
  }
  // Not ASCII in the ROM of the HD44780.
  if (c == 0x5c) {
    return "\u00a5";
  }
  if (c == 0x7e) {
    return "\u2192";
  }
  if (c == 0x7f) {
    return "\u2190";
  }
  if (c < 32 || c > 126) {
    return "\u2588";
  }
  return std::string(1, c);
}

static std::string Draw(const Module& m, const std::string& chip,
                        const std::string& status) {
  static const char* const names[] = {
    "clock out", "gate out", "cv out", "audio out", "audio in", "gate in"
  };
  std::string out = "\033[H";
  out += "  Module tester, " + chip + " in the simulator\033[K\n\n";
  // Green on black, as the LCD.
  out += "  \u250c";
  for (int i = 0; i < 16; ++i) out += "\u2500";
  out += "\u2510\033[K\n";
  for (int row = 0; row < 2; ++row) {
    out += "  \u2502\033[30;42m";
    std::string line = m.raw_line(row);
    for (int i = 0; i < 16; ++i) {
      out += LcdCharacter(static_cast<uint8_t>(line[i]));
    }
    out += "\033[0m\u2502\033[K\n";
  }
  out += "  \u2514";
  for (int i = 0; i < 16; ++i) out += "\u2500";
  out += "\u2518\033[K\n\n";
  // The LED of each button.
  for (int i = 0; i < 6; ++i) {
    bool lit = m.leds() & (1 << i);
    char key[64];
    snprintf(key, sizeof(key), "  %s%d %s\033[0m", lit ? "\033[1;31m\u25cf " :
        "\u25cb ", i + 1, names[i]);
    out += key;
  }
  out += "\033[K\n\n";
  char outputs[160];
  snprintf(outputs, sizeof(outputs),
      "  clock %s   gate %s   CV %+6.3fV\033[K\n",
      m.output_high(OUTPUT_CLOCK) ? "\u25a0" : "\u25a1",
      m.output_high(OUTPUT_GATE) ? "\u25a0" : "\u25a1", m.cv());
  out += outputs;
  out += "  " + status + "\033[K\n\n";
  out += "  1-6 page buttons   \u2190 \u2192 (a d) turn   Enter/space click\033[K\n";
  out += "  z: 1 hour without any action (screensaver)   q: quit\033[K\n";
  return out;
}

int main(int argc, char** argv) {
  if (argc < 3 || argc > 5) {
    printf("usage: %s chip hex_file [symbols] [eeprom_file]\n", argv[0]);
    return 1;
  }
  if (!isatty(STDIN_FILENO)) {
    printf("%s: needs a terminal\n", argv[0]);
    return 1;
  }
  std::string chip = argv[1];
  std::map<std::string, uint16_t> symbols;
  if (argc >= 4) {
    symbols = LoadSymbols(argv[3]);
  }
  const char* eeprom_file = argc >= 5 ? argv[4] : NULL;
  std::vector<uint8_t> eeprom;
  if (eeprom_file) {
    eeprom = LoadEeprom(eeprom_file);
  }

  Module m(chip, argv[2], eeprom);
  SetUpTerminal();

  std::string status = eeprom_file && !eeprom.empty() ?
      "EEPROM read from " + std::string(eeprom_file) : "EEPROM erased";
  double start = NowMs();
  double simulated = 0;
  double last_draw = -kDrawIntervalMs;
  double speed_since = start;
  double speed_simulated = 0;
  int speed = 100;
  std::string last_screen;
  std::string pending;

  while (!quit) {
    char keys[32];
    ssize_t n = read(STDIN_FILENO, keys, sizeof(keys));
    if (n > 0) {
      pending.append(keys, n);
    }
    // Each action runs the module for as long as the key would be held.
    while (!pending.empty() && !quit) {
      char c = pending[0];
      size_t used = 1;
      double before = m.cycle() * 1000.0 / kCpuFrequency;
      if (c == '\033') {
        if (pending.size() < 3) {
          break;  // The rest of the arrow comes with the next read.
        }
        if (pending[1] == '[' && pending[2] == 'C') {
          m.Turn(1);
        } else if (pending[1] == '[' && pending[2] == 'D') {
          m.Turn(-1);
        }
        used = 3;
      } else if (c >= '1' && c <= '6') {
        m.Press(static_cast<Button>(c - '1'));
      } else if (c == 'd' || c == '+') {
        m.Turn(1);
      } else if (c == 'a' || c == '-') {
        m.Turn(-1);
      } else if (c == '\n' || c == '\r' || c == ' ') {
        m.Click();
      } else if (c == 'z') {
        if (symbols.count("_ZN13module_tester2Ui11input_time_E") &&
            symbols.count("_ZN6avrlib19timer0_millisecondsE")) {
          uint32_t now = m.ReadRam32(symbols["_ZN6avrlib19timer0_millisecondsE"]);
          m.WriteRam32(symbols["_ZN13module_tester2Ui11input_time_E"],
              now - kIdleJumpMs);
          status = "1 hour without any action";
        } else {
          status = "z needs the symbols of this firmware";
        }
      } else if (c == 'q') {
        quit = 1;
      }
      pending.erase(0, used);
      simulated += m.cycle() * 1000.0 / kCpuFrequency - before;
    }

    // Real time, or as fast as the simulator can.
    double now = NowMs();
    if (simulated < now - start) {
      m.Run(kSliceMs);
      simulated += kSliceMs;
      speed_simulated += kSliceMs;
      if (simulated < now - start - 500) {
        // Too slow: don't try to catch up.
        start = now - simulated;
      }
    } else {
      usleep(1000);
    }
    // The outputs are only shown: the recorded words and edges are not needed.
    m.ClearDacWords();
    m.ClearEdges();

    now = NowMs();
    if (now - speed_since > 1000) {
      speed = int(speed_simulated * 100 / (now - speed_since) + 0.5);
      speed_since = now;
      speed_simulated = 0;
    }
    if (now - last_draw >= kDrawIntervalMs) {
      last_draw = now;
      char speed_text[64];
      snprintf(speed_text, sizeof(speed_text), "speed %d%% of the module   ",
          speed);
      std::string screen = Draw(m, chip, speed_text + status);
      if (screen != last_screen) {
        fputs(screen.c_str(), stdout);
        fflush(stdout);
        last_screen = screen;
      }
    }
  }

  if (eeprom_file) {
    // Lets the module finish its writes.
    m.WaitUntilSaved();
    SaveEeprom(eeprom_file, m.eeprom());
  }
  return 0;
}
