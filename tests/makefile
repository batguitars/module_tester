# Tests which run on a PC, without the module: "make -f tests/makefile".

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

.PHONY: test

test:	$(TEST)
		$(TEST)

$(TEST):	$(SOURCES) $(HEADERS) module_tester/signal_generator.cc tests/makefile
		mkdir -p $(BUILD_DIR)
		$(CXX) $(CXXFLAGS) -o $@ $(SOURCES)
