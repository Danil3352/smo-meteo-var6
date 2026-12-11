CXX := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Wpedantic -Iinclude

.PHONY: all run clean
all: smo

smo: src/main.cpp src/smo.cpp src/statistics.cpp include/smo.hpp include/statistics.hpp
	$(CXX) $(CXXFLAGS) src/main.cpp src/smo.cpp src/statistics.cpp -o smo

run: smo
	./smo

clean:
	rm -f smo
