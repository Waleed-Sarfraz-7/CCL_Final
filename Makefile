CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -O2 -pthread -Isrc
SRCS = src/main.cpp src/buffer.cpp src/lexer.cpp src/parser.cpp
BIN = mini_compiler

all: $(BIN)

$(BIN): $(SRCS) $(wildcard src/*.h)
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(BIN)

clean:
	rm -f $(BIN)

test: $(BIN)
	powershell -ExecutionPolicy Bypass -File tests/run_tests.ps1

bench: $(BIN)
	powershell -ExecutionPolicy Bypass -File tests/run_benchmark.ps1

.PHONY: all clean test bench
