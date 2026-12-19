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

This erases the MIDI bootloader, if there is one. The calibration, the settings and the
presets are kept if the fuses are those of the makefile. If they are lost, write them back:

    avrdude -p m644p -c avrispmkII -P usb -B 4 -U eeprom:w:eeprom_backup.hex:i

## Building

The firmware can be built for the ATmega644 (default) or the ATmega644P:

    git submodule update --init avrlib
    make               # ATmega644
    make CHIP=644p     # ATmega644P

Both chips have different signatures: check which one your module has. Each chip has
its own directory in `build/`.

To build the code and flash a blank chip (add `CHIP=644p` for a 644P):

    make -f module_tester/makefile bootstrap

## Tests and releases

The tests of the CV output run on a PC, without the module:

    make -f tests/makefile

The complete firmware can be tested too, in a simulator ([simavr](https://github.com/buserror/simavr)):
startup, screen, buttons, words sent to the DAC, fixed voltages and CPU time; and settings,
presets and calibration after a restart, a power cut or an upgrade. This takes a few minutes.
On Debian:

    sudo apt install libsimavr-dev libelf-dev
    make && make CHIP=644p
    make -f tests/makefile simulator

GitHub runs them and builds the firmware for both chips on each push. To publish a
release with the `.hex` files, push a version tag:

    git tag v1.1
    git push origin v1.1

A tag with a dash, like `v1.1-rc1`, is marked as a pre-release.
