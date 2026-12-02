CXX      ?= g++
CXXFLAGS ?= -O2 -std=c++17 -Wall
RAYLIB   := $(shell pkg-config --cflags --libs raylib 2>/dev/null)

SRC := src/main.cpp src/world.cpp src/mesher.cpp src/entities.cpp src/savegame.cpp
LIB := src/world.cpp src/mesher.cpp src/entities.cpp src/savegame.cpp

barnocraft: $(SRC)
	$(CXX) $(CXXFLAGS) $(SRC) -o $@ $(RAYLIB)

logic_test: tests/logic_test.cpp $(LIB)
	$(CXX) $(CXXFLAGS) -Isrc tests/logic_test.cpp $(LIB) -o $@

.PHONY: test clean
test: logic_test
	./logic_test

clean:
	rm -f barnocraft logic_test
