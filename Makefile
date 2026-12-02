CXX      ?= g++
CXXFLAGS ?= -O2 -std=c++17 -Wall
RAYLIB   := $(shell pkg-config --cflags --libs raylib 2>/dev/null)

barnocraft: barnocraft.cpp textures.png
	$(CXX) $(CXXFLAGS) barnocraft.cpp -o $@ $(RAYLIB)

textures.png: make_textures.py
	python3 make_textures.py

clean:
	rm -f barnocraft
