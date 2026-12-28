CXX ?= g++
CXXFLAGS ?= -O3 -std=c++17 -Wall -Wextra -pedantic -ffp-contract=off
.PHONY: all test clean
all: bench soak
bench: bench.cpp BloomTrial3.hpp ../bloom_trial02/BloomTrial2.hpp ../bloom_trial02/VintageAdc.hpp
	$(CXX) $(CXXFLAGS) bench.cpp -o bench
soak: soak.cpp BloomTrial3.hpp ../bloom_trial02/BloomTrial2.hpp ../bloom_trial02/VintageAdc.hpp
	$(CXX) $(CXXFLAGS) soak.cpp -o soak
test: all
	./bench
	./soak
clean:
	$(RM) bench soak
