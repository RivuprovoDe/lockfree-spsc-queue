# Lock-Free SPSC Ring Buffer (C++)

A single-producer single-consumer (SPSC) lock-free ring buffer in C++17,
benchmarked against a naive mutex-protected `std::queue`. Built as a
small systems-programming exercise in the kind of low-latency messaging
primitive used to pass data between threads (e.g. market-data thread →
strategy thread) in high-performance / trading systems, without lock
contention.

## What's here

```
include/
  spsc_queue.hpp     Lock-free SPSC ring buffer (header-only)
  mutex_queue.hpp     Naive mutex-guarded baseline queue, for comparison
benchmark/
  benchmark.cpp       Throughput + latency benchmark, with optional CPU pinning
tests/
  test_spsc_queue.cpp Correctness tests (ordering, capacity boundary, no loss/duplication under concurrency)
Makefile
```

## Design

- **Power-of-two capacity** — the requested capacity is rounded up so
  index wraparound is a bitmask (`& mask_`) instead of a modulo.
- **Acquire/release ordering, not sequential consistency** — the
  producer only ever writes `tail_` and reads `head_`; the consumer
  only ever writes `head_` and reads `tail_`. Because each side only
  needs to *observe* the other's progress, acquire/release atomics are
  sufficient and cheaper than the default `memory_order_seq_cst`.
- **Cache-line padding** — `head_` and `tail_` are each aligned to 64
  bytes (`alignas(64)`) so they sit on separate cache lines. Without
  this, every push/pop would cause **false sharing**: the producer
  writing `tail_` would invalidate the consumer's cached copy of the
  line holding `head_`, even though the two counters are logically
  independent, forcing constant cross-core cache traffic.
- **One slot always kept empty** — the classic ring-buffer trick to
  distinguish "full" from "empty" using only two indices, at the cost
  of one wasted slot.

## Building

Requires a C++17 compiler and pthreads (Linux/macOS).

```bash
make          # builds and runs tests, builds benchmark
make test     # correctness tests only
make benchmark
```

## Running the benchmark

```bash
./bin/benchmark [num_messages] [--pin]
```

- `num_messages` — how many messages to push/pop (default 1,000,000)
- `--pin` — pin the producer to core 0 and consumer to core 1 via
  `pthread_setaffinity_np`, to reduce scheduler-induced jitter and
  cross-core migration. Requires a machine with ≥2 logical cores.

Example:

```bash
./bin/benchmark 1000000 --pin
```

### Sample results

Measured in this dev environment (**single logical core**, so both
threads time-share one CPU — absolute latencies are inflated by
scheduling overhead and are much higher than you'd see on real
hardware; the point is the *relative* comparison):

```
== MutexQueue (baseline) ==
  throughput : 7,467,462 msgs/sec
  latency p50: 6,151,209 ns
  latency p99: 10,565,214 ns

== SPSCQueue (lock-free) ==
  throughput : 12,290,697 msgs/sec
  latency p50: 2,143,139 ns
  latency p99: 2,873,778 ns

== Summary ==
  SPSC throughput vs mutex : 1.65x
  SPSC p99 latency reduction: 72.8%
```

On a real multi-core machine (recommended: run with `--pin` on a
machine with ≥2 free physical cores), expect per-message latencies in
the **tens to low hundreds of nanoseconds** for the SPSC queue, versus
**microseconds** for the mutex-based queue, since lock acquisition,
kernel futex contention, and thread wake-up dominate the mutex path.
If you re-run this on your own machine, drop your numbers into this
README as a second data point.

## Testing correctness

`tests/test_spsc_queue.cpp` checks:
1. Strict FIFO ordering on a single thread
2. Correct full/empty boundary (`capacity - 1` usable slots)
3. Under real concurrency (2M messages across producer/consumer
   threads): no message is lost, duplicated, or reordered

## Possible extensions

- Batch push/pop API to amortize atomic operations over multiple
  elements
- Multi-producer / multi-consumer variant (MPMC) using a different
  synchronization scheme
- Huge-page backed buffer allocation to reduce TLB pressure
- Compare against `boost::lockfree::spsc_queue` as an additional
  baseline
