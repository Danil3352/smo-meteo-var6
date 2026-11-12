CXX := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Wpedantic -Iinclude

.PHONY: all run clean
all: smo

smo: src/main.cpp src/smo.cpp include/smo.hpp
	$(CXX) $(CXXFLAGS) src/main.cpp src/smo.cpp -o smo

run: smo
	./smo

clean:
	rm -f smo
