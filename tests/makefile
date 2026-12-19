# Tests which run on a PC, without the module:
#   make -f tests/makefile             CV code only, compiled for the PC.
#   make -f tests/makefile simulator   .hex files of the 644 and 644P, which have
#                                      to be built before, in a simulator. Needs
#                                      the packages libsimavr-dev and libelf-dev.

BUILD_DIR      = build/tests/
CXX            = g++
# The headers in tests/stubs replace those which need an AVR. Left shifts of
# negative numbers are allowed, since gcc defines them.
CXXFLAGS       = -std=gnu++11 -g -O1 -w -fshort-enums \
			-fsanitize=undefined -fno-sanitize-recover=undefined \
			-fno-sanitize=shift-base \
			-D__PROG_TYPES_COMPAT__ -DF_CPU=20000000 -Itests/stubs -I.
TEST           = $(BUILD_DIR)signal_generator_test
SOURCES        = tests/signal_generator_test.cc module_tester/resources.cc
HEADERS        = $(wildcard module_tester/*.h tests/stubs/*/*.h)

.PHONY: test simulator

test:	$(TEST)
		$(TEST)

$(TEST):	$(SOURCES) $(HEADERS) module_tester/signal_generator.cc tests/makefile
		mkdir -p $(BUILD_DIR)
		$(CXX) $(CXXFLAGS) -o $@ $(SOURCES)

SIMULATOR_TEST = $(BUILD_DIR)simulator_test

simulator:	simulator_644 simulator_644p

simulator_%:	$(SIMULATOR_TEST)
		$(AVRLIB_TOOLS_PATH)avr-nm build/module_tester_$*/module_tester.elf \
			> $(BUILD_DIR)symbols_$*.txt
		$(SIMULATOR_TEST) atmega$* build/module_tester_$*/module_tester.hex \
			$(BUILD_DIR)symbols_$*.txt \
			build/module_tester_bootloader_$*/module_tester_bootloader.hex \
			build/module_tester_$*/module_tester.syx

$(SIMULATOR_TEST):	$(wildcard tests/simulator/*) tests/makefile
		mkdir -p $(BUILD_DIR)
		$(CXX) -std=gnu++11 -g -O2 -Wall -I. -o $@ \
			tests/simulator/*.cc -lsimavr -lelf
