#pragma once

#include <mutex>
#include <queue>

// Naive baseline: a std::queue guarded by a std::mutex.
// Used only as a comparison point against SPSCQueue in the benchmark.
template <typename T>
class MutexQueue {
public:
    explicit MutexQueue(size_t /*capacity*/) {}

    bool try_push(const T& item) {
        std::lock_guard<std::mutex> lock(mutex_);
        queue_.push(item);
        return true;
    }

    bool try_pop(T& out) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (queue_.empty()) return false;
        out = queue_.front();
        queue_.pop();
        return true;
    }

private:
    std::mutex mutex_;
    std::queue<T> queue_;
};
