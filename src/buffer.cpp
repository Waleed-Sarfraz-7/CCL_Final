#include "buffer.h"

namespace mini {

// ===========================================================================
// SingleBufferSource
// ===========================================================================

SingleBufferSource::SingleBufferSource(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return;              // empty stream -> immediate EOF
    in.seekg(0, std::ios::end);
    std::streamoff size = in.tellg();
    if (size > 0) {
        data_.resize(static_cast<size_t>(size));
        in.seekg(0, std::ios::beg);
        in.read(data_.data(), size);
        data_.resize(static_cast<size_t>(in.gcount()));
    }
}

int SingleBufferSource::next() {
    if (pos_ >= data_.size()) return -1;    // EOF
    char c = data_[pos_++];
    if (c == '\n') line_++;
    return static_cast<unsigned char>(c);
}

// ===========================================================================
// DoubleBufferSource
// ===========================================================================

DoubleBufferSource::DoubleBufferSource(const std::string& path, size_t capacity)
    : capacity_(capacity < 2 ? 2 : capacity) {
    slot_[0].resize(capacity_);
    slot_[1].resize(capacity_);
    file_.open(path, std::ios::binary);
    // The producer thread starts filling Buffer 1 immediately. From this
    // point on, I/O runs concurrently with whatever the calling thread does.
    producer_ = std::thread(&DoubleBufferSource::producerLoop, this);
}

DoubleBufferSource::~DoubleBufferSource() {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        stopping_ = true;
    }
    cv_space_.notify_all();
    cv_data_.notify_all();
    if (producer_.joinable()) producer_.join();
}

// Producer thread: alternately fill Buffer 1 and Buffer 2 from the file and
// hand them to the consumer in FIFO order.
void DoubleBufferSource::producerLoop() {
    int mine = 0;                            // next slot this thread will fill
    while (true) {
        {
            // Bounded-buffer rule: wait while both buffers still hold
            // unconsumed data. When unblocked, 'mine' is guaranteed to be
            // a buffer the consumer has already finished with.
            std::unique_lock<std::mutex> lk(mtx_);
            cv_space_.wait(lk, [&] {
                return stopping_ || filledQ_.size() < 2;
            });
            if (stopping_) {
                producer_done_ = true;
                cv_data_.notify_all();
                return;
            }
        }

        // File I/O happens OUTSIDE the lock so the consumer can keep
        // reading the other buffer meanwhile (this is the whole point of
        // double buffering).
        size_t n = 0;
        if (file_.is_open()) {
            file_.read(slot_[mine].data(),
                       static_cast<std::streamsize>(capacity_));
            n = static_cast<size_t>(file_.gcount());
        }

        {
            std::lock_guard<std::mutex> lk(mtx_);
            len_[mine] = n;
            buffers_filled_.fetch_add(1);
            if (n > 0) filledQ_.push_back(mine);   // publish in FIFO order
            if (n < capacity_ || file_.eof()) {
                producer_done_ = true;             // physical end of input
            }
        }
        cv_data_.notify_all();

        if (n < capacity_ || file_.eof()) break;
        mine ^= 1;                           // alternate: Buffer 1 <-> Buffer 2
    }
}

int DoubleBufferSource::next() {
    while (true) {
        // Fast path: still inside the active buffer.
        if (pos_ < len_[active_]) {
            char c = slot_[active_][pos_++];
            if (c == '\n') line_++;
            return static_cast<unsigned char>(c);
        }

        // Boundary reached: release the exhausted buffer to the producer
        // queue and wait for the next filled one (in file order).
        {
            std::unique_lock<std::mutex> lk(mtx_);
            if (!filledQ_.empty() && filledQ_.front() == active_) {
                filledQ_.pop_front();        // hand the empty slot back
                lk.unlock();
                cv_space_.notify_one();      // wake producer so it refills it
                lk.lock();
            }

            cv_data_.wait(lk, [&] {
                return stopping_ || producer_done_ || !filledQ_.empty();
            });

            if (filledQ_.empty()) return -1;   // EOF (or shutdown)
            active_ = filledQ_.front();        // SWITCH BUFFERS (oldest first)
            pos_ = 0;
        }
        // Loop continues: serve the first character of the new buffer.
    }
}

} // namespace mini
