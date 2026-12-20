# Copyright 2013 Emilie Gillet..
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.

VERSION        = 1.0
MCU_NAME       = 644
TARGET         = module_tester
PACKAGES       = avrlib module_tester
RESOURCES      = module_tester/resources
# Speed matters more than size here: with -Os, there is not enough CPU time to
# render both the audio and the CV.
EXTRA_DEFINES  = -DDISABLE_DEFAULT_UART_RX_ISR -O2
EXTRA_LD_FLAGS = ,-u,vfprintf -lprintf_flt
SYSEX_FLAGS    = --page_size=128 --device_id=127

LFUSE          = ff
HFUSE          = d6
EFUSE          = fd
LOCK           = 2f

include module_tester/chip.mk
include avrlib/makefile.mk

# avrlib shares the code which saves the registers between all the functions. This
# is smaller, but takes several percent of the CPU time.
CXXFLAGS      += -mno-call-prologues

# Firmware for the MIDI bootloader: "make syx". Replaces the rule of avrlib, which
# needs Python 2.
$(BUILD_DIR)%.syx: $(BUILD_DIR)%.hex
	python3 bootloader/hex2syx.py $< $@

include $(DEP_FILE)
