# Host test for the voltage range (hold button + pot) with the real segment
# generator: make -f stages/test/voltage_range.mk test
CXX ?= c++
CXXFLAGS = -std=c++11 -O2 -g -Wall -Werror -Wno-unused-local-typedefs -I. \
	-fsanitize=address,undefined -DTEST
SRC = stages/test/voltage_range_test.cc stages/segment_generator.cc \
	stages/quantizer.cc stages/resources.cc tides2/ramp/ramp_extractor.cc \
	stmlib/dsp/units.cc stmlib/utils/random.cc
BIN = build/voltage_range_test/voltage_range_test

$(BIN): $(SRC) stages/segment_generator.h stages/voltage_range.h
	mkdir -p build/voltage_range_test
	$(CXX) $(CXXFLAGS) $(SRC) -o $@

test: $(BIN)
	$(BIN)

.PHONY: test
