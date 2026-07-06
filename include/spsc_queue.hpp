#pragma once

#include <atomic>
#include <cstddef>
#include <type_traits>
#include <new>

// Single-Producer Single-Consumer lock-free ring buffer.
//
// Design notes:
//  - Capacity is rounded up to a power of two so index wraparound
//    can be done with a bitmask instead of a modulo.
//  - head_ is written only by the consumer, tail_ only by the producer.
//    Each side only *reads* the other side's atomic, so we use
//    acquire/release ordering instead of full sequential consistency —
//    this is what makes the queue meaningfully faster than a naive
//    mutex-protected queue.
//  - head_ and tail_ are placed on separate cache lines (aligned to
//    64 bytes, the common x86-64 cache line size) to avoid false
//    sharing: without this, the producer writing tail_ would
//    invalidate the consumer's cache line holding head_ (and vice
//    versa) on every single operation, even though the two variables
//    are logically independent.
template <typename T>
class SPSCQueue {
public:
    explicit SPSCQueue(size_t capacity)
        : capacity_(round_up_pow2(capacity)),
          mask_(capacity_ - 1),
          buffer_(static_cast<T*>(::operator new[](capacity_ * sizeof(T)))) {
        head_.store(0, std::memory_order_relaxed);
        tail_.store(0, std::memory_order_relaxed);
    }

    ~SPSCQueue() {
        // Drain any remaining constructed elements.
        T tmp;
        while (try_pop(tmp)) {}
        ::operator delete[](buffer_);
    }

    SPSCQueue(const SPSCQueue&) = delete;
    SPSCQueue& operator=(const SPSCQueue&) = delete;

    // Producer side. Returns false if the queue is full.
    bool try_push(const T& item) {
        const size_t tail = tail_.load(std::memory_order_relaxed);
        const size_t next_tail = (tail + 1) & mask_;

        // Acquire: synchronizes with the consumer's release-store to head_,
        // so we correctly see space the consumer just freed up.
        if (next_tail == head_.load(std::memory_order_acquire)) {
            return false; // full
        }

        new (&buffer_[tail]) T(item);

        // Release: publishes the newly constructed element to the consumer.
        tail_.store(next_tail, std::memory_order_release);
        return true;
    }

    // Consumer side. Returns false if the queue is empty.
    bool try_pop(T& out) {
        const size_t head = head_.load(std::memory_order_relaxed);

        // Acquire: synchronizes with the producer's release-store to tail_,
        // so we correctly see the element it just published.
        if (head == tail_.load(std::memory_order_acquire)) {
            return false; // empty
        }

        out = buffer_[head];
        buffer_[head].~T();

        // Release: publishes the freed slot back to the producer.
        head_.store((head + 1) & mask_, std::memory_order_release);
        return true;
    }

    size_t capacity() const { return capacity_; }

private:
    static size_t round_up_pow2(size_t v) {
        size_t p = 1;
        while (p < v) p <<= 1;
        return p;
    }

    const size_t capacity_;
    const size_t mask_;
    T* buffer_;

    alignas(64) std::atomic<size_t> head_; // consumer-owned
    alignas(64) std::atomic<size_t> tail_; // producer-owned
};
