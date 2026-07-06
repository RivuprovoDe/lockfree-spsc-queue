// Benchmark: SPSCQueue (lock-free) vs MutexQueue (naive baseline)
//
// Measures:
//   - Throughput: messages/sec pushed+popped across two threads
//   - Per-message latency: time from push to successful pop,
//     reported as min / p50 / p99 / max in nanoseconds
//
// Usage:
//   ./benchmark [num_messages] [--pin]
//
//   --pin  Pin producer to core 0 and consumer to core 1 with
//          pthread_setaffinity_np. Requires >=2 logical cores.
//          Demonstrates the latency impact of avoiding OS thread
//          migration and cross-core cache effects.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "../include/spsc_queue.hpp"
#include "../include/mutex_queue.hpp"

#ifdef __linux__
#include <pthread.h>
#include <sched.h>
#endif

using clock_type = std::chrono::steady_clock;

struct Message {
    uint64_t send_time_ns;
};

static uint64_t now_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               clock_type::now().time_since_epoch())
        .count();
}

static void pin_to_core(int core_id) {
#ifdef __linux__
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(core_id, &cpuset);
    pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset);
#else
    (void)core_id;
#endif
}

struct Stats {
    double throughput_msgs_per_sec;
    uint64_t latency_min_ns;
    uint64_t latency_p50_ns;
    uint64_t latency_p99_ns;
    uint64_t latency_max_ns;
};

template <typename QueueT>
Stats run_benchmark(const char* name, size_t num_messages, bool pin) {
    QueueT queue(1 << 16); // 65536 slots
    std::vector<uint64_t> latencies(num_messages);

    std::atomic<bool> start{false};

    std::thread producer([&] {
        if (pin) pin_to_core(0);
        while (!start.load(std::memory_order_acquire)) { /* spin */ }
        for (size_t i = 0; i < num_messages; ++i) {
            Message msg{now_ns()};
            while (!queue.try_push(msg)) {
                std::this_thread::yield();
            }
        }
    });

    std::thread consumer([&] {
        if (pin) pin_to_core(1);
        while (!start.load(std::memory_order_acquire)) { /* spin */ }
        for (size_t i = 0; i < num_messages; ++i) {
            Message msg;
            while (!queue.try_pop(msg)) {
                std::this_thread::yield();
            }
            latencies[i] = now_ns() - msg.send_time_ns;
        }
    });

    auto t0 = clock_type::now();
    start.store(true, std::memory_order_release);

    producer.join();
    consumer.join();
    auto t1 = clock_type::now();

    double elapsed_sec =
        std::chrono::duration<double>(t1 - t0).count();

    std::sort(latencies.begin(), latencies.end());

    Stats s{};
    s.throughput_msgs_per_sec = num_messages / elapsed_sec;
    s.latency_min_ns = latencies.front();
    s.latency_p50_ns = latencies[latencies.size() * 50 / 100];
    s.latency_p99_ns = latencies[latencies.size() * 99 / 100];
    s.latency_max_ns = latencies.back();

    std::printf("== %s ==\n", name);
    std::printf("  throughput : %.0f msgs/sec\n", s.throughput_msgs_per_sec);
    std::printf("  latency min: %lu ns\n", (unsigned long)s.latency_min_ns);
    std::printf("  latency p50: %lu ns\n", (unsigned long)s.latency_p50_ns);
    std::printf("  latency p99: %lu ns\n", (unsigned long)s.latency_p99_ns);
    std::printf("  latency max: %lu ns\n", (unsigned long)s.latency_max_ns);
    std::printf("\n");

    return s;
}

int main(int argc, char** argv) {
    size_t num_messages = 1'000'000;
    bool pin = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--pin") {
            pin = true;
        } else {
            num_messages = static_cast<size_t>(std::stoul(arg));
        }
    }

    std::printf("Messages per run: %zu | CPU pinning: %s\n\n",
                num_messages, pin ? "ON" : "OFF");

    Stats mutex_stats =
        run_benchmark<MutexQueue<Message>>("MutexQueue (baseline)",
                                            num_messages, pin);
    Stats spsc_stats =
        run_benchmark<SPSCQueue<Message>>("SPSCQueue (lock-free)",
                                           num_messages, pin);

    double throughput_gain =
        spsc_stats.throughput_msgs_per_sec / mutex_stats.throughput_msgs_per_sec;
    double p99_reduction =
        1.0 - (double)spsc_stats.latency_p99_ns / (double)mutex_stats.latency_p99_ns;

    std::printf("== Summary ==\n");
    std::printf("  SPSC throughput vs mutex : %.2fx\n", throughput_gain);
    std::printf("  SPSC p99 latency reduction: %.1f%%\n", p99_reduction * 100.0);

    return 0;
}
