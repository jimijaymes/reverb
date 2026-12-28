CXX ?= g++
CXXFLAGS ?= -O3 -std=c++17 -Wall -Wextra -pedantic
PYTHON ?= python3

.PHONY: all run clean
all: trial probe
trial: trial.cpp BloomTrial.hpp
	$(CXX) $(CXXFLAGS) trial.cpp -o trial
probe: probe.cpp BloomTrial.hpp
	$(CXX) $(CXXFLAGS) probe.cpp -o probe
run: all
	$(PYTHON) run_trials.py
	$(PYTHON) render_live.py
clean:
	$(RM) trial probe
