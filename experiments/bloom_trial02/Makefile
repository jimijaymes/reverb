CXX ?= g++
CXXFLAGS ?= -O3 -std=c++17 -Wall -Wextra -pedantic
PYTHON ?= python3

.PHONY: all run clean
all: trial02 adc_probe
trial02: trial02.cpp BloomTrial2.hpp VintageAdc.hpp
	$(CXX) $(CXXFLAGS) trial02.cpp -o trial02
adc_probe: adc_probe.cpp VintageAdc.hpp
	$(CXX) $(CXXFLAGS) adc_probe.cpp -o adc_probe
run: all
	$(PYTHON) run_controls.py
clean:
	$(RM) trial02 adc_probe
