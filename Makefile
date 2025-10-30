CXX = g++
CXXFLAGS = -O2 -std=c++17 -Wall `ncursesw6-config --cflags 2>/dev/null || echo "-I/usr/include"` 
LDLIBS = -lncursesw
SRC = src/main.cpp
BIN = sentinel-gui

all: $(BIN)

$(BIN): $(SRC)
	$(CXX) $(CXXFLAGS) $(SRC) -o $(BIN) $(LDLIBS)

clean:
	rm -f $(BIN)
