CXX := g++
CXXFLAGS := -std=c++17 -O3 -Wall -Wextra -pthread

.PHONY: all clean test benchmark

all: benchmark test

benchmark: benchmark/benchmark.cpp include/spsc_queue.hpp include/mutex_queue.hpp
	$(CXX) $(CXXFLAGS) benchmark/benchmark.cpp -o bin/benchmark

test: tests/test_spsc_queue.cpp include/spsc_queue.hpp
	$(CXX) $(CXXFLAGS) tests/test_spsc_queue.cpp -o bin/test_spsc_queue
	./bin/test_spsc_queue

clean:
	rm -rf bin

$(shell mkdir -p bin)
