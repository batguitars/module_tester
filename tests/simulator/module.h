// The module around the simulated ATmega644: LCD, buttons, encoder, LEDs, DAC.
//
// The chip is simulated by simavr, with the firmware of the .hex file. Three of
// its peripherals are replaced (see module.cc), since simavr 1.6 doesn't have
// the timer mode of the firmware, and its SPI is 125 times too slow.

#ifndef TESTS_SIMULATOR_MODULE_H_
#define TESTS_SIMULATOR_MODULE_H_

#include <stdint.h>

#include <deque>
#include <functional>
#include <string>
#include <vector>

#include <simavr/sim_avr.h>

static const uint32_t kCpuFrequency = 20000000;

enum Button {
  BUTTON_CLOCK_OUT,
  BUTTON_GATE_OUT,
  BUTTON_CV_OUT,
  BUTTON_AUDIO_OUT,
  BUTTON_AUDIO_IN,
  BUTTON_GATE_IN
};

enum Output {
  OUTPUT_CLOCK,
  OUTPUT_GATE,
  OUTPUT_CV,
  OUTPUT_AUDIO
};

enum Input {
  INPUT_GATE,
  INPUT_AUDIO
};

// The DAC and the output stage. All errors in mV at the output, for which a
// DAC code is 3mV.
struct DacModel {
  double gain;  // Relative error.
  double offset;
  double periodic;  // Peak to peak, with a period of 128 codes.

  double Output(double code) const;
};

struct DacWord {
  uint64_t cycle;
  uint16_t value;
  bool is_cv() const { return value & 0x8000; }
  uint16_t code() const { return value & 0x0fff; }
};

// A change of the clock or gate output.
struct Edge {
  uint64_t cycle;
  bool high;
};

class Module {
 public:
  // With an erased EEPROM, if it is empty.
  Module(const std::string& chip, const std::string& hex_file,
         const std::vector<uint8_t>& eeprom = std::vector<uint8_t>());
  ~Module();

  // To be called before Run(): from now on, the module starts with it.
  void InstallBootloader(const std::string& hex_file);
  // The whole flash, with the bootloader.
  std::vector<uint8_t> flash() const;
  void set_flash(const std::vector<uint8_t>& flash);

  void Run(double ms);
  // Runs until this text is on the screen. Returns false after the timeout.
  bool WaitForText(const std::string& text, double timeout_ms = 3500);

  void Press(Button button, double ms = 40);
  void Click();
  // Contact of the encoder switch, for tests of its bounce.
  void SetSwitch(bool closed) { SetPinC(0, !closed); }
  // A byte on the MIDI input, which takes 0.32ms.
  void SendMidi(uint8_t byte);
  // By default, slowly enough to have no acceleration.
  void Turn(int increment, double interval_ms = 55);
  // Contacts of the encoder, for tests of their bounce: 1 or 2.
  void SetEncoder(int contact, bool closed) { SetPinC(contact, !closed); }
  // Selects the line which has this name on the current sub-page, and turns the
  // encoder until it has this value.
  bool SetLine(const std::string& name, const std::string& value);
  // Selects the line which has this name on the current sub-page. Returns its
  // row on the screen, or -1.
  int SelectLine(const std::string& name);

  // In the first column: '>' edit, '#' do something, '~' nothing, and arrows to
  // the other lines: '^' up, '_' down, '=' both. Other custom characters: '*'.
  std::string line(int row) const;
  std::string screen() const { return line(0) + "|" + line(1); }
  // The bytes received by the LCD, without the replacement of line().
  std::string raw_line(int row) const;
  uint8_t leds() const { return leds_; }

  // The words received by the DAC since ClearDacWords().
  const std::vector<DacWord>& dac_words() const { return dac_words_; }
  void ClearDacWords() { dac_words_.clear(); }
  // Average CV output, as a voltmeter would see it, in mV.
  double MeasureCv(const DacModel& dac, double ms = 50);

  // Level of the clock or gate output.
  bool output_high(Output output) const { return output_high_[output]; }

  // CV output in volts, with an ideal DAC. Smoothed (0.5ms), as for a VCO.
  double cv() const { return cv_; }

  // Changes of OUTPUT_CLOCK or OUTPUT_GATE since ClearEdges().
  const std::vector<Edge>& edges(Output output) const { return edges_[output]; }
  void ClearEdges() { edges_[0].clear(); edges_[1].clear(); }
  uint64_t cycle() const { return avr_->cycle; }
  // RAM of the firmware, at an address from Symbol(): for the tests which
  // can't wait for minutes.
  uint32_t ReadRam32(uint16_t address) const;
  void WriteRam32(uint16_t address, uint32_t value);

  // Signals on the inputs. Each of these replaces the previous one.
  void SetInput(Input input, bool high);
  // The frequency is read at the start of each period, in Hz.
  void SetOscillator(Input input, std::function<double()> frequency,
                     double duty = 0.5);
  void SetOscillator(Input input, double frequency, double duty = 0.5);
  // A cable from an output.
  void ConnectInput(Input input, Output output, double delay_ms = 0);

  const std::vector<uint8_t>& eeprom() const { return eeprom_; }
  // What is left in the EEPROM if the power is cut now: a byte which is being
  // written is already erased.
  std::vector<uint8_t> EepromAfterPowerCut() const;
  // Runs until nothing has been written for 100ms.
  void WaitUntilSaved();
  // Bytes written since the start.
  int num_eeprom_writes() const { return num_eeprom_writes_; }

  // Problems which should never happen.
  int num_resets() const { return num_resets_; }
  int num_spi_errors() const { return num_spi_errors_; }
  // Accesses to the EEPROM while it is busy.
  int num_eeprom_errors() const { return num_eeprom_errors_; }
  // Interrupts of the DAC which were lost, because the previous one was late.
  int num_missed_interrupts() const { return num_missed_interrupts_; }

  // Address in RAM of the buffers of the generator: the interrupt should never
  // find them empty.
  void WatchBuffer(uint16_t read_ptr, uint16_t write_ptr, uint8_t size,
                   int period);
  int num_underruns() const { return num_underruns_; }
  // Lowest level of any buffer, in percent, since the beginning.
  int smallest_margin() const { return smallest_margin_; }
  // Lowest number of samples in this buffer, since the last call.
  int TakeLowestLevel(int index);
  // Share of the CPU time used by all the interrupts, since the last call.
  double InterruptLoad();

 private:
  struct Buffer {
    uint16_t read_ptr;
    uint16_t write_ptr;
    uint8_t size;
    int period;
    int lowest_level;
  };
  struct OverflowTimer {
    Module* module;
    int index;
    uint16_t control_a;
    uint32_t period;
    avr_int_vector_t vector;
  };

  struct InputState {
    Module* module;
    Input input;
    std::function<double()> frequency;
    double duty;
    double next;  // Cycle of the next edge of the oscillator.
    double period;
    bool oscillator_high;
    int source;  // Output at the other end of the cable, or -1.
    uint64_t delay;
    std::deque<Edge> delayed;
  };

  void Unplug(Input input);
  void DriveInput(Input input, bool high);
  void OnOutput(Output output, bool high);
  static avr_cycle_count_t OnOscillator(avr_t* avr, avr_cycle_count_t when,
                                        void* p);
  static avr_cycle_count_t OnDelayedEdge(avr_t* avr, avr_cycle_count_t when,
                                         void* p);
  static void OnPortD(avr_irq_t* irq, uint32_t value, void* p);

  void LoadHex(const std::string& hex_file);
  void ReplaceSpi();
  void ReplaceEeprom();
  void ReplaceTimer(int index, uint16_t control_a, uint16_t mask, uint8_t vector);
  void Connect(char port, void (*callback)(avr_irq_t*, uint32_t, void*));
  void SetPin(char port, int pin, bool value);
  void SetPinC(int pin, bool value);
  void OnDacInterrupt();
  void OnLcdNibble(bool is_data, uint8_t nibble);
  void OnLcdByte(bool is_data, uint8_t byte);

  static avr_cycle_count_t OnSpiDone(avr_t* avr, avr_cycle_count_t when, void* p);
  static void OnEepromWrite(avr_t* avr, avr_io_addr_t address, uint8_t v, void* p);
  static uint8_t OnEepromRead(avr_t* avr, avr_io_addr_t address, void* p);
  static void OnSpiWrite(avr_t* avr, avr_io_addr_t address, uint8_t v, void* p);
  static avr_cycle_count_t OnOverflow(avr_t* avr, avr_cycle_count_t when, void* p);
  static void OnTimerWrite(avr_t* avr, avr_io_addr_t address, uint8_t v, void* p);
  static uint8_t OnPinCRead(avr_t* avr, avr_io_addr_t address, void* p);
  static void OnPortA(avr_irq_t* irq, uint32_t value, void* p);
  static void OnPortB(avr_irq_t* irq, uint32_t value, void* p);
  static void OnPortC(avr_irq_t* irq, uint32_t value, void* p);

  avr_t* avr_;
  OverflowTimer timers_[2];

  std::vector<uint8_t> eeprom_;
  uint64_t eeprom_ready_;  // Cycle at which the last write is finished.
  uint64_t eeprom_unlocked_;  // Until this cycle, a write can start.
  uint16_t eeprom_address_;  // Of the last write.
  int num_eeprom_writes_;
  int num_eeprom_errors_;

  bool spi_busy_;
  std::vector<uint8_t> spi_bytes_;
  std::vector<DacWord> dac_words_;
  uint8_t port_a_;
  uint8_t port_b_;
  uint8_t port_c_;
  uint8_t port_d_;
  uint8_t pins_c_;  // Levels of the inputs.

  double cv_;
  bool output_high_[4];
  std::vector<Edge> edges_[2];
  InputState inputs_[2];

  bool lcd_4_bits_;
  bool lcd_second_nibble_;
  bool lcd_cgram_;
  uint8_t lcd_high_nibble_;
  uint8_t lcd_address_;
  char lcd_[128];
  char lcd_raw_[128];

  uint8_t buttons_;
  uint8_t button_register_;
  uint8_t led_register_;
  uint8_t leds_;

  std::vector<Buffer> buffers_;
  uint32_t interrupt_counter_;
  int num_resets_;
  int num_spi_errors_;
  int num_missed_interrupts_;
  int num_underruns_;
  int smallest_margin_;
  uint64_t load_start_;
  uint64_t interrupt_cycles_;
};

#endif  // TESTS_SIMULATOR_MODULE_H_
