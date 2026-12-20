Eurorack module tester.

This project is a test signal generator for Eurorack synth modules. It also provides frequency/clock measurement tools, and a +/12V and +5V power supply - making it a compact "all in one" box for powering and debugging a module.

Original developer: Emilie Gillet (emilie.o.gillet@gmail.com)

The firmware is released under a GPL3.0 license. The PCB layouts and schematics are released under a Creative Commons cc-by-sa 3.0 license.

See [MANUAL.md](MANUAL.md) for all the functions.

## Updating a module

Modules have either an ATmega644 or an ATmega644P. The functions are the same, but each
has its own file in the [releases](https://github.com/batguitars/module_tester/releases):

| Chip | Signature | File | avrdude option |
|---|---|---|---|
| ATmega644, 644A | 1E 96 09 | `module_tester_atmega644.hex` | `-p m644` |
| ATmega644P, 644PA | 1E 96 0A | `module_tester_atmega644p.hex` | `-p m644p` |

This needs an ISP programmer; replace `avrispmkII` if you have another one. The examples
are for a 644P: for a 644, change both the option and the file.

1. Read the name on the chip, or its signature. If avrdude reports another chip than
   the one after `-p`, use the other line of the table. Don't force it with `-F`.

       avrdude -p m644p -c avrispmkII -P usb -B 10 -v

2. Save the firmware and the calibration. Use other names for each module: the CV
   calibration is only right for the module it was made on.

       avrdude -p m644p -c avrispmkII -P usb -B 4 -U flash:r:flash_backup.hex:i -U eeprom:r:eeprom_backup.hex:i

3. Write the new firmware. avrdude verifies it.

       avrdude -p m644p -c avrispmkII -P usb -B 4 -U flash:w:module_tester_atmega644p.hex:i

This erases the MIDI bootloader, if there is one: to keep it, see the next section. The calibration, the settings and the
presets are kept if the fuses are those of the makefile. If they are lost, write them back:

    avrdude -p m644p -c avrispmkII -P usb -B 4 -U eeprom:w:eeprom_backup.hex:i

## MIDI bootloader

The bootloader is optional. Once it is installed, the firmware can be updated through the
MIDI input, without a programmer. It is a separate file for each chip, and takes the
last 1KB of the flash.

### Installing it

This needs an ISP programmer. The examples are for a 644P: for a 644, use `-p m644` and
the `atmega644` files. First save the firmware and the calibration, as above.

1. Set the fuses. This also protects the calibration from the next step. Check the values
   before pressing Enter: wrong fuses can make the chip unusable.

       avrdude -p m644p -c avrispmkII -P usb -B 10 -U efuse:w:0xfd:m -U hfuse:w:0xd6:m -U lfuse:w:0xff:m

2. Write the firmware and the bootloader with a single command: writing one of them alone
   erases the other one. The lock bits prevent the bootloader from overwriting itself.

       avrdude -p m644p -c avrispmkII -P usb -B 4 -U flash:w:module_tester_atmega644p.hex:i -U flash:w:module_tester_bootloader_atmega644p.hex:i -U lock:w:0xef:m

3. To check it, switch the module off, then switch it on while pressing the encoder. Every
   second LED is lit: the bootloader is waiting. Switch the module off and on again to
   start the firmware.

### Updating through MIDI

1. Get `module_tester_atmega644p.syx`, or `module_tester_atmega644.syx` for a 644, from the
   [releases](https://github.com/batguitars/module_tester/releases) after v1.1. Or build
   it with `make CHIP=644p syx`, in `build/module_tester_644p/`. It needs Python 3. To
   convert another `.hex` file: `bootloader/hex2syx.py firmware.hex firmware.syx`.
2. Switch the module on while pressing the encoder.
3. Send the file to the MIDI input, with a pause of 250ms after each SysEx message. On
   Linux, with the port shown by `amidi -l`:

       amidi -p hw:1,0,0 -i 250 -s module_tester_atmega644p.syx

   The LEDs show the progress, and the new firmware starts at the end, after about 90
   seconds. If it doesn't, start again from step 2: the bootloader is still there.

The calibration, the settings and the presets are kept.

## Building

The firmware can be built for the ATmega644 (default) or the ATmega644P:

    git submodule update --init avrlib
    make               # ATmega644
    make CHIP=644p     # ATmega644P

Both chips have different signatures: check which one your module has. Each chip has
its own directory in `build/`.

To build the code and flash a blank chip (add `CHIP=644p` for a 644P):

    make -f module_tester/makefile bootstrap

The version shown at power-on is the git tag: `v1.2+5` is 5 commits after `v1.2`, and a
`*` means that some files were modified.

## Tests and releases

The tests of the CV output run on a PC, without the module:

    make -f tests/makefile

The complete firmware can be tested too, in a simulator ([simavr](https://github.com/buserror/simavr)):

- startup, version, screen, buttons, words sent to the DAC, fixed voltages and CPU time;
- all the pages and values, editing, and the encoder;
- the outputs: clock, gate, CV, audio and envelopes, and their control by MIDI;
- the inputs: frequency, VCO tuner (with a simulated VCO), drift, pulses, delay, cable
  test and MIDI monitor;
- settings, presets and calibration after a restart, a power cut or an upgrade;
- updates with the MIDI bootloader.

This takes about 15 minutes.
On Debian:

    sudo apt install libsimavr-dev libelf-dev
    for chip in 644 644p; do
      make CHIP=$chip all syx
      make -f bootloader/makefile CHIP=$chip
    done
    make -f tests/makefile simulator

GitHub runs them and builds the firmware for both chips on each push. To publish a
release with the `.hex` files, push a version tag:

    git tag v1.1
    git push origin v1.1

A tag with a dash, like `v1.1-rc1`, is marked as a pre-release.
