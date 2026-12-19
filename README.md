Eurorack module tester.

This project is a test signal generator for Eurorack synth modules. It also provides frequency/clock measurement tools, and a +/12V and +5V power supply - making it a compact "all in one" box for powering and debugging a module.

Original developer: Emilie Gillet (emilie.o.gillet@gmail.com)

The firmware is released under a GPL3.0 license. The PCB layouts and schematics are released under a Creative Commons cc-by-sa 3.0 license.

See [MANUAL.md](MANUAL.md) for all the functions.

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
