// A ring buffer for audio (requirements 5.2).
//
// The microphone task pushes samples in; the SD-card task pulls them out.  If
// the card stalls for a moment the audio simply waits here instead of being
// lost.  Safe for exactly one writer task and one reader task.
#pragma once

#include <atomic>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace sg {

class RingBuffer {
public:
    // `storage` is memory you provide (PSRAM on the device), `size` bytes long.
    void begin(uint8_t* storage, size_t size) {
        buf_ = storage;
        size_ = size;
        head_.store(0);
        tail_.store(0);
        dropped_.store(0);
    }

    size_t capacity() const { return size_ ? size_ - 1 : 0; }

    size_t available() const {  // bytes waiting to be read
        size_t head = head_.load(std::memory_order_acquire);
        size_t tail = tail_.load(std::memory_order_acquire);
        return head >= tail ? head - tail : size_ - tail + head;
    }

    size_t freeSpace() const { return capacity() - available(); }

    // Add bytes.  If there is not room for all of them, NONE are added and the
    // loss is counted (better a clean gap than half a sample).
    bool write(const uint8_t* data, size_t len) {
        if (len > freeSpace()) {
            dropped_.fetch_add(len);
            return false;
        }
        size_t head = head_.load(std::memory_order_relaxed);
        size_t first = len < size_ - head ? len : size_ - head;
        memcpy(buf_ + head, data, first);
        memcpy(buf_, data + first, len - first);
        head_.store((head + len) % size_, std::memory_order_release);
        return true;
    }

    // Take up to `maxLen` bytes out.  Returns how many were taken.
    size_t read(uint8_t* out, size_t maxLen) {
        size_t have = available();
        size_t len = maxLen < have ? maxLen : have;
        size_t tail = tail_.load(std::memory_order_relaxed);
        size_t first = len < size_ - tail ? len : size_ - tail;
        memcpy(out, buf_ + tail, first);
        memcpy(out + first, buf_, len - first);
        tail_.store((tail + len) % size_, std::memory_order_release);
        return len;
    }

    // Throw away anything waiting and reset the lost-audio counter.
    void clear() {
        tail_.store(head_.load());
        dropped_.store(0);
    }

    size_t droppedBytes() const { return dropped_.load(); }

private:
    uint8_t* buf_ = nullptr;
    size_t size_ = 0;
    std::atomic<size_t> head_{0};
    std::atomic<size_t> tail_{0};
    std::atomic<size_t> dropped_{0};
};

}  // namespace sg
