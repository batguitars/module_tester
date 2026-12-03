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

ifeq ($(wildcard avrlib/avrlib.h),)
$(error avrlib is missing: run "git submodule update --init avrlib")
endif

override BUILD_DIR = $(BUILD_ROOT)$(TARGET)_$(CHIP)/

# Use the first avrdude in the PATH, not the one installed with the compiler.
ifneq ($(origin AVRDUDE),command line)
override AVRDUDE = avrdude
endif
