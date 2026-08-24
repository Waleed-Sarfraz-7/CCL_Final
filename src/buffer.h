#ifndef MINI_BUFFER_H
#define MINI_BUFFER_H

// ============================================================================
// Input buffering strategies for the Mini Compiler lexer.
//
// Both strategies implement the same forward-only CharSource interface, so
// the Lexer works unchanged on top of either one. They perform exactly the
// same lexical work; only the buffering strategy differs:
//
//   SingleBufferSource : the WHOLE input file is loaded into one contiguous
//                        buffer up front; the lexer then walks over memory.
//
//   DoubleBufferSource : the file is streamed through TWO fixed-size buffers
//                        (Buffer 1 / Buffer 2). A dedicated PRODUCER THREAD
//                        keeps filling the buffer the lexer is not currently
//                        reading, so I/O overlaps with consumption.
//
// Double-buffering contract (Dragon-book style, adapted to streaming):
//   * While the lexer (consumer) reads characters from the ACTIVE buffer,
//     the producer thread fills the OTHER buffer with the next chunk.
//   * When the consumer reaches the end of the active buffer's data, it
//     releases that buffer back to the producer, waits until SOME buffer
//     holds fresh data, switches to it and continues. Tokens therefore
//     cross buffer boundaries transparently.
//   * End of input is signalled with a flag; next() then returns -1 (EOF).
//
// Threading model (producer-consumer over a bounded queue of 2 slots):
//   * One std::thread (producer) fills buffers from the file.
//   * The calling thread (consumer) runs the lexer.
//   * Shared state is protected by ONE std::mutex; two
//     std::condition_variable objects coordinate hand-off:
//         - cv_space_ : producer waits while both buffers hold unread data
//         - cv_data_  : consumer waits while no filled buffer exists
//   * filledQ_ holds the indices of buffers that contain unconsumed bytes,
//     in EXACTLY the order they were produced (FIFO). The consumer always
//    reads the oldest filled buffer, so bytes are delivered in file order.
//     A buffer counts as occupied until the consumer finishes reading it,
//     which guarantees the producer never touches a buffer in use.
//   * producer_done_ (set under the mutex) marks physical end-of-file.
// ============================================================================

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <stddef.h>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace mini {

// Forward-only character source: returns the next byte (0..255) or -1 at EOF.
class CharSource {
public:
    virtual ~CharSource() = default;
    virtual int next() = 0;
    virtual int line() const = 0;   // 1-based line number of the NEXT char
};

// ---------------------------------------------------------------------------
// Strategy 1: single buffer holding the entire input.
// ---------------------------------------------------------------------------
class SingleBufferSource : public CharSource {
public:
    explicit SingleBufferSource(const std::string& path);

    int next() override;
    int line() const override { return line_; }

private:
    std::vector<char> data_;
    size_t pos_ = 0;
    int line_ = 1;
};

// ---------------------------------------------------------------------------
// Strategy 2: two fixed-size buffers filled by a background producer thread.
// ---------------------------------------------------------------------------
class DoubleBufferSource : public CharSource {
public:
    static constexpr size_t DEFAULT_CAPACITY = 4096;  // bytes per buffer

    explicit DoubleBufferSource(const std::string& path,
                                size_t capacity = DEFAULT_CAPACITY);
    ~DoubleBufferSource() override;

    int next() override;
    int line() const override { return line_; }

    // Statistics (useful for tests / benchmarks).
    size_t buffersFilled() const { return buffers_filled_.load(); }
    size_t capacity() const { return capacity_; }

private:
    void producerLoop();

    std::ifstream file_;
    size_t capacity_;

    // The two physical buffers. While the lexer reads one of them, the
    // producer fills the other with the next chunk of the file.
    std::vector<char> slot_[2];
    size_t len_[2] = {0, 0};   // valid bytes currently stored in each slot
    size_t pos_ = 0;           // read position inside the active slot
    int    active_ = 0;        // which slot the lexer is currently reading

    // --- synchronization (see header comment) ---
    std::mutex mtx_;
    std::condition_variable cv_space_;   // producer: waits for a free slot
    std::condition_variable cv_data_;    // consumer: waits for filled data
    std::deque<int> filledQ_;            // filled slots, FIFO file order
    bool producer_done_ = false;
    bool stopping_ = false;

    std::thread producer_;
    std::atomic<size_t> buffers_filled_{0};
    int line_ = 1;
};

} // namespace mini

#endif // MINI_BUFFER_H
