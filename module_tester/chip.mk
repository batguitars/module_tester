# Selects the microcontroller: "make CHIP=644" (default) or "make CHIP=644p".
#
# To be included before avrlib/makefile.mk. Each chip has its own build
# directory, since object files can't be mixed. Both use avrlib's 644P support.

CHIP           ?= 644

ifeq ($(CHIP),644)
override MCU   = atmega644
override DMCU  = m644
# The ATmega644 has no second serial port.
EXTRA_DEFINES += -include module_tester/atmega644.h
else ifeq ($(CHIP),644p)
override MCU   = atmega644p
override DMCU  = m644p
else
$(error CHIP must be 644 or 644p)
endif

# avrlib functions without a return statement crash at -O2 (blank LCD), and the
# submodule can't carry the fix: see patches/avrlib-missing-returns.patch.
AVRLIB_PATCH   = patches/avrlib-missing-returns.patch
ifneq ($(MAKECMDGOALS),patch_avrlib)
AVRLIB_FIXES  := $(shell \
    grep -c 'value; return \*this;' avrlib/avrlib.h 2>/dev/null; \
    grep -c 'return 1;' avrlib/devices/hd44780_lcd.h 2>/dev/null; \
    grep -c 'return WriteData(character);' avrlib/devices/hd44780_lcd.h 2>/dev/null; \
    grep -c 'return t;' avrlib/time.cc 2>/dev/null)
ifneq ($(AVRLIB_FIXES),4 3 1 1)
ifeq ($(wildcard avrlib/avrlib.h),)
$(error avrlib is missing: run "git submodule update --init avrlib", then "make -f module_tester/chip.mk patch_avrlib")
else
$(error avrlib is not patched, the LCD would stay blank: run "make -f module_tester/chip.mk patch_avrlib")
endif
endif
endif

override BUILD_DIR = $(BUILD_ROOT)$(TARGET)_$(CHIP)/

# Use the first avrdude in the PATH, not the one installed with the compiler.
ifneq ($(origin AVRDUDE),command line)
override AVRDUDE = avrdude
endif

# "all" must remain the default target.
.DEFAULT_GOAL := all

patch_avrlib:
	@if patch -d avrlib -p1 -R -f --dry-run < $(AVRLIB_PATCH) >/dev/null; then \
		echo "avrlib is already patched"; \
	else \
		patch -d avrlib -p1 --forward -r - < $(AVRLIB_PATCH); \
	fi

.PHONY: patch_avrlib
