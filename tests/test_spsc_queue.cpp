// Correctness tests for SPSCQueue:
//   1. Basic push/pop ordering on a single thread
//   2. Full/empty boundary behavior
//   3. Concurrent producer/consumer: every value 0..N-1 arrives
//      exactly once, in order, with no loss or duplication.

#include <atomic>
#include <cassert>
#include <cstdio>
#include <thread>
#include <vector>

#include "../include/spsc_queue.hpp"

static void test_basic_order() {
    SPSCQueue<int> q(8);
    for (int i = 0; i < 5; ++i) {
        assert(q.try_push(i));
    }
    for (int i = 0; i < 5; ++i) {
        int out = -1;
        assert(q.try_pop(out));
        assert(out == i);
    }
    int out;
    assert(!q.try_pop(out)); // empty now
    std::printf("[PASS] test_basic_order\n");
}

static void test_full_boundary() {
    // capacity rounds up to 8; one slot is always kept empty
    // to distinguish full from empty, so max usable = capacity - 1 = 7
    SPSCQueue<int> q(8);
    int pushed = 0;
    while (q.try_push(pushed)) {
        ++pushed;
    }
    assert(pushed == 7);
    std::printf("[PASS] test_full_boundary (usable capacity = %d)\n", pushed);
}

static void test_concurrent_no_loss() {
    constexpr size_t N = 2'000'000;
    SPSCQueue<size_t> q(1024);
    std::vector<size_t> received;
    received.reserve(N);

    std::thread producer([&] {
        for (size_t i = 0; i < N; ++i) {
            while (!q.try_push(i)) std::this_thread::yield();
        }
    });

    std::thread consumer([&] {
        for (size_t i = 0; i < N; ++i) {
            size_t val;
            while (!q.try_pop(val)) std::this_thread::yield();
            received.push_back(val);
        }
    });

    producer.join();
    consumer.join();

    assert(received.size() == N);
    for (size_t i = 0; i < N; ++i) {
        assert(received[i] == i); // strict FIFO order preserved
    }
    std::printf("[PASS] test_concurrent_no_loss (%zu messages, in order, no loss)\n", N);
}

int main() {
    test_basic_order();
    test_full_boundary();
    test_concurrent_no_loss();
    std::printf("\nAll tests passed.\n");
    return 0;
}
