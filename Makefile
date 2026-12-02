CXX      ?= g++
CXXFLAGS ?= -O2 -std=c++17 -Wall
RAYLIB   := $(shell pkg-config --cflags --libs raylib 2>/dev/null)

barnocraft: barnocraft.cpp
	$(CXX) $(CXXFLAGS) barnocraft.cpp -o $@ $(RAYLIB)

clean:
	rm -f barnocraft
