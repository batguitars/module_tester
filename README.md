Eurorack module tester.

This project is a test signal generator for Eurorack synth modules. It also provides frequency/clock measurement tools, and a +/12V and +5V power supply - making it a compact "all in one" box for powering and debugging a module.

Original developer: Emilie Gillet (emilie.o.gillet@gmail.com)

The firmware is released under a GPL3.0 license. The PCB layouts and schematics are released under a Creative Commons cc-by-sa 3.0 license.

See [MANUAL.md](MANUAL.md) for all the functions.

## Building

The firmware can be built for the ATmega644 (default) or the ATmega644P:

    git submodule update --init avrlib
    make -f module_tester/chip.mk patch_avrlib
    make               # ATmega644
    make CHIP=644p     # ATmega644P

Both chips have different signatures: check which one your module has. Each chip has
its own directory in `build/`.

To build the code and flash a blank chip (add `CHIP=644p` for a 644P):

    make -f module_tester/makefile bootstrap
