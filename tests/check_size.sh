#!/bin/sh
# Checks that the firmware leaves room for the bootloader and the stack:
# tests/check_size.sh build/module_tester_644/module_tester.elf
set -e
SIZE="${AVRLIB_TOOLS_PATH}avr-size"
MAX_FLASH=64512  # The bootloader starts at 0xfc00.
MAX_RAM=3072     # Of 4096 bytes, the rest is for the stack.

for elf in "$@"; do
  "$SIZE" "$elf" | awk -v elf="$elf" -v max_flash=$MAX_FLASH \
      -v max_ram=$MAX_RAM 'NR == 2 {
    flash = $1 + $2
    ram = $2 + $3
    printf "%s: flash %d/%d, RAM %d/%d\n", elf, flash, max_flash, ram, max_ram
    found = 1
    bad = flash > max_flash || ram > max_ram
  }
  END { exit !found || bad }'
done
