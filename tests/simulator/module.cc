#include "tests/simulator/module.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <simavr/avr_eeprom.h>
#include <simavr/avr_ioport.h>
#include <simavr/avr_uart.h>
#include <simavr/sim_hex.h>
#include <simavr/sim_io.h>

// Data addresses of the registers, the same for the ATmega644 and 644P.
static const uint16_t kPinc = 0x26;
static const uint16_t kTccr0a = 0x44;
static const uint16_t kTimsk0 = 0x6e;
static const uint16_t kBootloaderAddress = 0xfc00;
static const uint16_t kEecr = 0x3f;
static const uint16_t kEedr = 0x40;
static const uint16_t kEear = 0x41;
static const uint16_t kSpcr = 0x4c;
static const uint16_t kSpsr = 0x4d;
static const uint16_t kSpdr = 0x4e;
static const uint16_t kTccr2a = 0xb0;
static const uint16_t kTimsk2 = 0x70;
static const uint8_t kTimer0OverflowVector = 18;
static const uint8_t kTimer2OverflowVector = 11;

static void Fail(const char* message) {
  printf("simulator: %s\n", message);
  exit(1);
}

double DacModel::Output(double code) const {
  double phase = fmod(code, 128.0) / 128.0;
  return (2048 - code) * 3.0 * (1.0 + gain) + offset -
      periodic * 2.0 * fabs(phase - 0.5);
}

Module::Module(const std::string& chip, const std::string& hex_file,
               const std::vector<uint8_t>& eeprom)
    : eeprom_(eeprom), eeprom_ready_(0), eeprom_unlocked_(0),
      eeprom_address_(0), num_eeprom_writes_(0), num_eeprom_errors_(0),
      spi_busy_(false), port_a_(0), port_b_(0), port_c_(0), port_d_(0),
      pins_c_(0xff), cv_(0), lcd_4_bits_(false),
      lcd_second_nibble_(false), lcd_cgram_(false), lcd_high_nibble_(0),
      lcd_address_(0), buttons_(0xff), button_register_(0xff),
      led_register_(0), leds_(0), interrupt_counter_(0), num_resets_(0),
      num_spi_errors_(0), num_missed_interrupts_(0), num_underruns_(0),
      smallest_margin_(100),
      load_start_(0), interrupt_cycles_(0) {
  memset(lcd_, ' ', sizeof(lcd_));
  memset(lcd_raw_, ' ', sizeof(lcd_raw_));
  avr_ = avr_make_mcu_by_name(chip.c_str());
  if (!avr_) {
    Fail("unknown chip");
  }
  avr_init(avr_);
  avr_->frequency = kCpuFrequency;
  avr_->log = LOG_ERROR;

  // An erased flash is full of 0xff.
  memset(avr_->flash, 0xff, avr_->flashend + 1);
  LoadHex(hex_file);
  avr_->codeend = avr_->flashend;

  eeprom_.resize(2048, 0xff);

  // By default, simavr sleeps when the serial port is polled.
  uint32_t uart_flags = 0;
  avr_ioctl(avr_, AVR_IOCTL_UART_SET_FLAGS('0'), &uart_flags);

  ReplaceEeprom();
  ReplaceSpi();
  ReplaceTimer(0, kTccr0a, kTimsk0, kTimer0OverflowVector);
  ReplaceTimer(1, kTccr2a, kTimsk2, kTimer2OverflowVector);
  Connect('A', &OnPortA);
  Connect('B', &OnPortB);
  Connect('C', &OnPortC);
  Connect('D', &OnPortD);
  avr_->io[AVR_DATA_TO_IO(kPinc)].r.c = &OnPinCRead;
  avr_->io[AVR_DATA_TO_IO(kPinc)].r.param = this;
  memset(output_high_, 0, sizeof(output_high_));
  for (int i = 0; i < 2; ++i) {
    inputs_[i].module = this;
    inputs_[i].input = static_cast<Input>(i);
    SetInput(static_cast<Input>(i), false);
  }
  SetPin('D', 0, true);
}

void Module::LoadHex(const std::string& hex_file) {
  ihex_chunk_p chunks = NULL;
  int num_chunks = read_ihex_chunks(hex_file.c_str(), &chunks);
  if (num_chunks <= 0) {
    Fail("can't read the .hex file");
  }
  for (int i = 0; i < num_chunks; ++i) {
    if (chunks[i].baseaddr + chunks[i].size > avr_->flashend + 1) {
      Fail("the .hex file is too large");
    }
    memcpy(avr_->flash + chunks[i].baseaddr, chunks[i].data, chunks[i].size);
  }
  free_ihex_chunks(chunks);
}

void Module::InstallBootloader(const std::string& hex_file) {
  LoadHex(hex_file);
  // As set by the fuses.
  avr_->reset_pc = kBootloaderAddress;
  avr_->pc = kBootloaderAddress;
}

std::vector<uint8_t> Module::flash() const {
  return std::vector<uint8_t>(avr_->flash, avr_->flash + avr_->flashend + 1);
}

void Module::set_flash(const std::vector<uint8_t>& flash) {
  std::copy(flash.begin(), flash.end(), avr_->flash);
}

Module::~Module() {
  avr_terminate(avr_);
}

void Module::Run(double ms) {
  uint64_t end = avr_->cycle + uint64_t(ms * kCpuFrequency / 1000);
  while (avr_->cycle < end) {
    bool in_interrupt = avr_->interrupts.running_ptr != 0;
    uint64_t start = avr_->cycle;
    uint32_t previous_pc = avr_->pc;
    int state = avr_run(avr_);
    if (in_interrupt) {
      interrupt_cycles_ += avr_->cycle - start;
    }
    if (state == cpu_Done || state == cpu_Crashed) {
      Fail("the firmware crashed");
    }
    if (avr_->pc == 0 && previous_pc != 0) {
      ++num_resets_;
    }
  }
}

double Module::InterruptLoad() {
  double load = double(interrupt_cycles_) / (avr_->cycle - load_start_);
  load_start_ = avr_->cycle;
  interrupt_cycles_ = 0;
  return load;
}

// EEPROM ----------------------------------------------------------------------
//
// simavr 1.6 is ready for the next byte at once. It takes 3.4ms.

void Module::ReplaceEeprom() {
  avr_->io[AVR_DATA_TO_IO(kEecr)].w.c = &OnEepromWrite;
  avr_->io[AVR_DATA_TO_IO(kEecr)].w.param = this;
  avr_->io[AVR_DATA_TO_IO(kEecr)].r.c = &OnEepromRead;
  avr_->io[AVR_DATA_TO_IO(kEecr)].r.param = this;
}

/* static */
void Module::OnEepromWrite(
    avr_t* avr, avr_io_addr_t address, uint8_t v, void* p) {
  Module* me = static_cast<Module*>(p);
  uint16_t i = (avr->data[kEear] | (avr->data[kEear + 1] << 8)) & 2047;
  bool busy = avr->cycle < me->eeprom_ready_;
  avr->data[kEecr] = v & 0x38;
  if (v & 1) {  // EERE
    me->num_eeprom_errors_ += busy;
    avr->data[kEedr] = me->eeprom_[i];
  } else if ((v & 2) && avr->cycle <= me->eeprom_unlocked_) {  // EEPE
    me->num_eeprom_errors_ += busy;
    me->eeprom_[i] = avr->data[kEedr];
    me->eeprom_address_ = i;
    me->eeprom_unlocked_ = 0;
    me->eeprom_ready_ = avr->cycle + kCpuFrequency / 10000 * 34;
    ++me->num_eeprom_writes_;
  } else if (v & 4) {  // EEMPE
    me->eeprom_unlocked_ = avr->cycle + 4;
  }
}

/* static */
uint8_t Module::OnEepromRead(avr_t* avr, avr_io_addr_t address, void* p) {
  Module* me = static_cast<Module*>(p);
  return (avr->data[kEecr] & 0x38) |
      (avr->cycle < me->eeprom_ready_ ? 2 : 0) |
      (avr->cycle <= me->eeprom_unlocked_ ? 4 : 0);
}

std::vector<uint8_t> Module::EepromAfterPowerCut() const {
  std::vector<uint8_t> bytes(eeprom_);
  if (avr_->cycle < eeprom_ready_) {
    bytes[eeprom_address_] = 0xff;
  }
  return bytes;
}

void Module::WaitUntilSaved() {
  int previous;
  do {
    previous = num_eeprom_writes_;
    Run(100);
  } while (num_eeprom_writes_ != previous);
}

// SPI -------------------------------------------------------------------------
//
// simavr 1.6 sends each byte in 100us, whatever the clock is.

void Module::ReplaceSpi() {
  avr_->io[AVR_DATA_TO_IO(kSpdr)].w.c = &OnSpiWrite;
  avr_->io[AVR_DATA_TO_IO(kSpdr)].w.param = this;
}

/* static */
void Module::OnSpiWrite(
    avr_t* avr, avr_io_addr_t address, uint8_t v, void* p) {
  Module* me = static_cast<Module*>(p);
  static const int dividers[4] = { 4, 16, 64, 128 };
  uint8_t control = avr->data[kSpcr];
  // Enabled, master, MSB first, mode 0.
  if ((control & 0x7c) != 0x50 || me->spi_busy_) {
    ++me->num_spi_errors_;
    return;
  }
  int divider = dividers[control & 3] >> (avr->data[kSpsr] & 1);
  avr->data[kSpdr] = v;
  avr->data[kSpsr] &= ~0x80;
  me->spi_busy_ = true;
  avr_cycle_timer_register(avr, 8 * divider, &OnSpiDone, me);
}

/* static */
avr_cycle_count_t Module::OnSpiDone(
    avr_t* avr, avr_cycle_count_t when, void* p) {
  Module* me = static_cast<Module*>(p);
  avr->data[kSpsr] |= 0x80;
  me->spi_busy_ = false;
  if (me->port_b_ & 0x10) {
    ++me->num_spi_errors_;  // The DAC is not selected.
  }
  me->spi_bytes_.push_back(avr->data[kSpdr]);
  return 0;
}

/* static */
void Module::OnPortB(avr_irq_t* irq, uint32_t value, void* p) {
  Module* me = static_cast<Module*>(p);
  bool was_selected = !(me->port_b_ & 0x10);
  me->port_b_ = value;
  if (was_selected && (value & 0x10)) {
    // The DAC only accepts 16 bits.
    if (me->spi_busy_ || (me->spi_bytes_.size() != 2 &&
        !me->spi_bytes_.empty())) {
      ++me->num_spi_errors_;
    } else if (me->spi_bytes_.size() == 2) {
      DacWord word = { me->avr_->cycle,
          uint16_t((me->spi_bytes_[0] << 8) | me->spi_bytes_[1]) };
      me->dac_words_.push_back(word);
      double volts = (2048 - word.code()) * 0.003;
      if (word.is_cv()) {
        me->cv_ += (volts - me->cv_) * 0.2;
      }
      // What an input sees, with some hysteresis.
      Output output = word.is_cv() ? OUTPUT_CV : OUTPUT_AUDIO;
      if (fabs(volts) > 0.1) {
        me->OnOutput(output, volts > 0);
      }
    }
    me->spi_bytes_.clear();
  }
}

double Module::MeasureCv(const DacModel& dac, double ms) {
  // The voltages which are already in the buffer.
  Run(10);
  ClearDacWords();
  Run(ms);
  double sum = 0;
  int count = 0;
  for (size_t i = 0; i < dac_words_.size(); ++i) {
    if (dac_words_[i].is_cv()) {
      sum += dac.Output(dac_words_[i].code());
      ++count;
    }
  }
  return count ? sum / count : NAN;
}

// Timers 0 and 2 --------------------------------------------------------------
//
// simavr 1.6 doesn't have their phase correct PWM mode, with an overflow every
// 510 clock periods. Timer 1 is used in normal mode, which simavr has.

void Module::ReplaceTimer(
    int index, uint16_t control_a, uint16_t mask, uint8_t vector) {
  OverflowTimer* timer = &timers_[index];
  memset(timer, 0, sizeof(OverflowTimer));
  timer->module = this;
  timer->index = index;
  timer->control_a = control_a;
  timer->vector.vector = vector;
  timer->vector.enable.reg = mask;
  timer->vector.enable.mask = 1;
  for (int i = 0; i < 2; ++i) {
    avr_->io[AVR_DATA_TO_IO(control_a + i)].w.c = &OnTimerWrite;
    avr_->io[AVR_DATA_TO_IO(control_a + i)].w.param = timer;
  }
}

/* static */
void Module::OnTimerWrite(
    avr_t* avr, avr_io_addr_t address, uint8_t v, void* p) {
  static const int dividers[2][8] = {
    { 0, 1, 8, 64, 256, 1024, 0, 0 },
    { 0, 1, 8, 32, 64, 128, 256, 1024 },
  };
  OverflowTimer* timer = static_cast<OverflowTimer*>(p);
  avr->data[address] = v;
  uint8_t mode = (avr->data[timer->control_a] & 3) |
      ((avr->data[timer->control_a + 1] & 8) >> 1);
  int divider = dividers[timer->index][avr->data[timer->control_a + 1] & 7];
  uint32_t period = mode == 1 ? 510 * divider : 0;
  if (period != timer->period) {
    timer->period = period;
    avr_cycle_timer_cancel(avr, &OnOverflow, timer);
    if (period) {
      avr_cycle_timer_register(avr, period, &OnOverflow, timer);
    }
  }
}

/* static */
avr_cycle_count_t Module::OnOverflow(
    avr_t* avr, avr_cycle_count_t when, void* p) {
  OverflowTimer* timer = static_cast<OverflowTimer*>(p);
  Module* me = timer->module;
  if (avr->data[timer->vector.enable.reg] & 1) {
    bool is_dac = timer->vector.vector == kTimer2OverflowVector;
    if (timer->vector.pending) {
      me->num_missed_interrupts_ += is_dac;
    } else {
      avr_raise_interrupt(avr, &timer->vector);
      if (is_dac) {
        me->OnDacInterrupt();
      }
    }
  }
  return when + timer->period;
}

uint32_t Module::ReadRam32(uint16_t address) const {
  // Little endian, as avr-gcc stores it.
  uint32_t value = 0;
  for (int i = 3; i >= 0; --i) {
    value = (value << 8) | avr_->data[address + i];
  }
  return value;
}

void Module::WriteRam32(uint16_t address, uint32_t value) {
  for (int i = 0; i < 4; ++i) {
    avr_->data[address + i] = (value >> (8 * i)) & 0xff;
  }
}

void Module::WatchBuffer(
    uint16_t read_ptr, uint16_t write_ptr, uint8_t size, int period) {
  Buffer buffer = { read_ptr, write_ptr, size, period, size };
  buffers_.push_back(buffer);
}

int Module::TakeLowestLevel(int index) {
  int level = buffers_[index].lowest_level;
  buffers_[index].lowest_level = buffers_[index].size;
  return level;
}

void Module::OnDacInterrupt() {
  for (size_t i = 0; i < buffers_.size(); ++i) {
    Buffer& b = buffers_[i];
    if (interrupt_counter_ % b.period == 0) {
      int level = (avr_->data[b.write_ptr] - avr_->data[b.read_ptr]) &
          (b.size - 1);
      if (level < b.lowest_level) {
        b.lowest_level = level;
      }
      num_underruns_ += level == 0;
      int margin = 100 * level / b.size;
      if (margin < smallest_margin_) {
        smallest_margin_ = margin;
      }
    }
  }
  ++interrupt_counter_;
}

// Ports -----------------------------------------------------------------------

void Module::Connect(
    char port, void (*callback)(avr_irq_t*, uint32_t, void*)) {
  avr_irq_register_notify(
      avr_io_getirq(avr_, AVR_IOCTL_IOPORT_GETIRQ(port), IOPORT_IRQ_REG_PORT),
      callback, this);
}

void Module::SetPin(char port, int pin, bool value) {
  avr_raise_irq(
      avr_io_getirq(avr_, AVR_IOCTL_IOPORT_GETIRQ(port), pin), value);
}

// simavr sets the inputs with a pull-up to 1 each time the port is written.
/* static */
uint8_t Module::OnPinCRead(avr_t* avr, avr_io_addr_t address, void* p) {
  Module* me = static_cast<Module*>(p);
  uint8_t direction = avr->data[kPinc + 1];
  avr->data[kPinc] = (avr->data[kPinc + 2] & direction) |
      (me->pins_c_ & ~direction);
  return avr->data[kPinc];
}

void Module::SetPinC(int pin, bool value) {
  pins_c_ = (pins_c_ & ~(1 << pin)) | (value << pin);
}

// LCD on port A: enable on pin 2, RS on pin 3, data on pins 4 to 7.
/* static */
void Module::OnPortA(avr_irq_t* irq, uint32_t value, void* p) {
  Module* me = static_cast<Module*>(p);
  if ((me->port_a_ & 4) && !(value & 4)) {
    me->OnLcdNibble(value & 8, (value >> 4) & 0x0f);
  }
  me->port_a_ = value;
}

void Module::OnLcdNibble(bool is_data, uint8_t nibble) {
  if (!lcd_4_bits_) {
    // Starts with 8 bits, of which only the upper ones are connected.
    lcd_4_bits_ = nibble == 2;
    return;
  }
  if (!lcd_second_nibble_) {
    lcd_high_nibble_ = nibble;
  } else {
    OnLcdByte(is_data, (lcd_high_nibble_ << 4) | nibble);
  }
  lcd_second_nibble_ = !lcd_second_nibble_;
}

void Module::OnLcdByte(bool is_data, uint8_t byte) {
  if (is_data) {
    if (!lcd_cgram_) {
      lcd_[lcd_address_] = byte >= 2 && byte <= 6 ? "^_=#~"[byte - 2] :
          (byte < 32 || byte > 126 ? '*' : byte);
      lcd_raw_[lcd_address_] = byte;
      lcd_address_ = (lcd_address_ + 1) & 0x7f;
    }
  } else if (byte & 0x80) {
    lcd_address_ = byte & 0x7f;
    lcd_cgram_ = false;
  } else if (byte & 0x40) {
    lcd_cgram_ = true;
  } else if (byte == 1) {
    memset(lcd_, ' ', sizeof(lcd_));
    memset(lcd_raw_, ' ', sizeof(lcd_raw_));
    lcd_address_ = 0;
    lcd_cgram_ = false;
  } else if (byte == 2) {
    lcd_address_ = 0;
    lcd_cgram_ = false;
  }
}

std::string Module::line(int row) const {
  return std::string(lcd_ + row * 64, 16);
}

std::string Module::raw_line(int row) const {
  return std::string(lcd_raw_ + row * 64, 16);
}

// Shift registers of the buttons and LEDs on port C: enable on pin 4, data of
// the LEDs on pin 5, data of the buttons on pin 6, clock on pin 7.
/* static */
void Module::OnPortC(avr_irq_t* irq, uint32_t value, void* p) {
  Module* me = static_cast<Module*>(p);
  uint8_t rising = value & ~me->port_c_;
  me->port_c_ = value;
  if (!(value & 0x10)) {
    me->button_register_ = me->buttons_;
  }
  if (rising & 0x80) {
    me->led_register_ = (me->led_register_ << 1) | ((value >> 5) & 1);
    me->button_register_ = (me->button_register_ << 1) | 1;
  }
  if (rising & 0x10) {
    me->leds_ = me->led_register_;
  }
  me->SetPinC(6, me->button_register_ & 0x80);
}

// Outputs and inputs of the module --------------------------------------------

// Clock output on pin 4, gate output on pin 3.
/* static */
void Module::OnPortD(avr_irq_t* irq, uint32_t value, void* p) {
  Module* me = static_cast<Module*>(p);
  uint8_t changed = value ^ me->port_d_;
  me->port_d_ = value;
  if (changed & 0x10) {
    me->OnOutput(OUTPUT_CLOCK, value & 0x10);
  }
  if (changed & 0x08) {
    me->OnOutput(OUTPUT_GATE, value & 0x08);
  }
}

void Module::OnOutput(Output output, bool high) {
  if (output_high_[output] == high) {
    return;
  }
  output_high_[output] = high;
  Edge edge = { avr_->cycle, high };
  if (output == OUTPUT_CLOCK || output == OUTPUT_GATE) {
    edges_[output].push_back(edge);
  }
  for (int i = 0; i < 2; ++i) {
    InputState& input = inputs_[i];
    if (input.source != output) {
      continue;
    }
    if (!input.delay) {
      DriveInput(input.input, high);
      continue;
    }
    if (input.delayed.empty()) {
      avr_cycle_timer_register(avr_, input.delay, &OnDelayedEdge, &input);
    }
    input.delayed.push_back(edge);
  }
}

// Both inputs are inverted: gate on pin 2, audio on pin 6.
void Module::DriveInput(Input input, bool high) {
  SetPin('D', input == INPUT_GATE ? 2 : 6, !high);
}

void Module::Unplug(Input input) {
  InputState& state = inputs_[input];
  avr_cycle_timer_cancel(avr_, &OnOscillator, &state);
  avr_cycle_timer_cancel(avr_, &OnDelayedEdge, &state);
  state.source = -1;
  state.delayed.clear();
}

void Module::SetInput(Input input, bool high) {
  Unplug(input);
  DriveInput(input, high);
}

void Module::SetOscillator(
    Input input, std::function<double()> frequency, double duty) {
  SetInput(input, false);
  InputState& state = inputs_[input];
  state.frequency = frequency;
  state.duty = duty;
  state.next = avr_->cycle + 100;
  state.oscillator_high = false;
  avr_cycle_timer_register(avr_, 100, &OnOscillator, &state);
}

void Module::SetOscillator(Input input, double frequency, double duty) {
  SetOscillator(input, [frequency]() { return frequency; }, duty);
}

/* static */
avr_cycle_count_t Module::OnOscillator(
    avr_t* avr, avr_cycle_count_t when, void* p) {
  InputState* state = static_cast<InputState*>(p);
  state->oscillator_high = !state->oscillator_high;
  if (state->oscillator_high) {
    state->period = kCpuFrequency / state->frequency();
    state->next += state->period * state->duty;
  } else {
    state->next += state->period * (1 - state->duty);
  }
  state->module->DriveInput(state->input, state->oscillator_high);
  return uint64_t(state->next);
}

void Module::ConnectInput(Input input, Output output, double delay_ms) {
  SetInput(input, output_high_[output]);
  inputs_[input].source = output;
  inputs_[input].delay = uint64_t(delay_ms * kCpuFrequency / 1000);
}

/* static */
avr_cycle_count_t Module::OnDelayedEdge(
    avr_t* avr, avr_cycle_count_t when, void* p) {
  InputState* state = static_cast<InputState*>(p);
  bool high = state->delayed.front().high;
  state->delayed.pop_front();
  state->module->DriveInput(state->input, high);
  return state->delayed.empty() ? 0 :
      state->delayed.front().cycle + state->delay;
}

// Controls --------------------------------------------------------------------

void Module::Press(Button button, double ms) {
  buttons_ = ~(1 << button);
  Run(ms);
  buttons_ = 0xff;
  Run(60);
}

void Module::Click() {
  SetPinC(0, false);
  Run(20);
  SetPinC(0, true);
  Run(60);
}

void Module::SendMidi(uint8_t byte) {
  avr_raise_irq(avr_io_getirq(
      avr_, AVR_IOCTL_UART_GETIRQ('0'), UART_IRQ_INPUT), byte);
  Run(0.32);
}

void Module::Turn(int increment, double interval_ms) {
  // At 55ms, the contacts change in 9ms, then there is time for the screen.
  double step = interval_ms < 36 ? interval_ms / 4 : 3;
  for (int i = 0; i < abs(increment); ++i) {
    int first = increment > 0 ? 2 : 1;
    int second = increment > 0 ? 1 : 2;
    SetPinC(first, false);
    Run(step);
    SetPinC(second, false);
    Run(step);
    SetPinC(first, true);
    Run(step);
    SetPinC(second, true);
    Run(interval_ms - 3 * step);
  }
}

bool Module::WaitForText(const std::string& text, double timeout_ms) {
  for (double t = 0; t < timeout_ms; t += 10) {
    if (screen().find(text) != std::string::npos) {
      return true;
    }
    Run(10);
  }
  return false;
}

int Module::SelectLine(const std::string& name) {
  // Finds the line from the top. The cursor is in the first column.
  Turn(-9);
  int row = -1;
  for (int i = 0; i < 9 && row < 0; ++i) {
    Run(20);  // Scrolling the whole screen takes up to 55ms.
    for (int j = 0; j < 2; ++j) {
      if (strchr(">#~", line(j)[0]) && line(j).find(name) == 1) {
        row = j;
      }
    }
    if (row < 0) {
      Turn(1);
    }
  }
  return row;
}

bool Module::SetLine(const std::string& name, const std::string& value) {
  int row = SelectLine(name);
  if (row < 0) {
    return false;
  }
  Click();
  bool found = false;
  // Towards a number, or otherwise down to the first value and then up.
  size_t column = line(row).find_last_of(" >") + 1;
  int direction = strchr("+-0123456789", value[0]) &&
      atof(line(row).c_str() + column) < atof(value.c_str()) ? 1 : -1;
  for (int pass = 0; pass < 2 && !found; ++pass, direction = -direction) {
    for (int i = 0; i < 260; ++i) {
      std::string text = line(row);
      // Right-aligned, after a space, or a cursor when it is edited.
      size_t start = text.size() - value.size();
      found = text.substr(start) == value &&
          (text[start - 1] == ' ' || text[start - 1] == '>');
      if (found) {
        break;
      }
      Turn(direction);
      if (line(row) == text) {
        break;  // First or last value.
      }
    }
  }
  Click();
  return found;
}
