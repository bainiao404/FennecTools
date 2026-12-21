// QoS frame writer (plan v2 §4.2): four lanes over a bounded, single-writer queue.
//
// The writer owns sequence numbers and encoding. Callers (core thread) only enqueue;
// a dedicated thread schedules frames by lane and hands each complete frame to an
// IFrameSink. The sink is responsible for the actual transport write (possibly on the
// Qt socket thread) and MUST invoke the completion exactly once when the frame was
// fully written or the link failed. Partial writes never leave a half frame on the wire.
#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "fennec/protocol/messages.h"

namespace fennec::transport {

enum class Lane { Control = 0, Realtime = 1, Interactive = 2, Bulk = 3 };
inline constexpr int kLaneCount = 4;

enum class SendStatus {
    Queued,
    Backpressured,  // Control lane full: retry later (never drop control frames)
    Busy,           // Bulk credit/limits exhausted or interactive queue full
    LinkDown,
    EncodeError,
};

enum class WriteStatus {
    Ok,
    LinkDown,
    Error,
    Dropped,  // Realtime backlog trimming
};

using WriteCompletion = std::function<void(WriteStatus)>;

class IFrameSink {
public:
    virtual ~IFrameSink() = default;

    // Called from the writer thread. Starts an asynchronous write of one complete frame.
    // Exactly one write is outstanding at a time. `completion` is invoked exactly once
    // from any thread after the frame is fully written or the link failed.
    virtual void writeFrame(std::vector<std::uint8_t> frame,
                            WriteCompletion completion) = 0;

    // Thread-safe quick check used when enqueueing.
    [[nodiscard]] virtual bool isOpen() const = 0;
};

struct FrameWriterConfig {
    std::size_t control_max_frames = 64;
    std::size_t realtime_max_frames = 128;
    std::size_t realtime_max_backlog = 3;
    std::size_t interactive_max_frames = 64;
    std::size_t interactive_max_bytes = 256 * 1024;
    std::size_t bulk_max_frames = 128;
    std::size_t bulk_max_bytes = 512 * 1024;
    int bulk_initial_credit = 8;
    int control_burst = 8;
    std::chrono::milliseconds write_timeout{3000};
};

struct LaneStats {
    std::size_t queued_frames = 0;
    std::size_t queued_bytes = 0;
    std::uint64_t sent_frames = 0;
    std::uint64_t sent_bytes = 0;
    std::uint64_t dropped_frames = 0;
    std::size_t max_depth = 0;
};

struct FrameWriterStats {
    LaneStats lanes[kLaneCount];
    std::uint64_t write_errors = 0;
    std::uint64_t write_timeouts = 0;
    std::uint64_t backpressure_events = 0;
    std::uint64_t busy_events = 0;
    int bulk_credit = 0;
};

class FrameWriter {
public:
    explicit FrameWriter(FrameWriterConfig config = {});
    ~FrameWriter();

    FrameWriter(const FrameWriter&) = delete;
    FrameWriter& operator=(const FrameWriter&) = delete;

    void start(IFrameSink& sink);
    void stop();

    // Thread-safe. Encodes the message (sequence allocated internally) and enqueues it.
    SendStatus send(const fennec::protocol::Message& message, Lane lane,
                    WriteCompletion completion = {});

    // Refill bulk credit (ACK or application-level completion).
    void addCredit(int frames);

    // Waits until every queued frame has been written. Returns false on timeout/stop.
    bool flush(std::chrono::milliseconds timeout);
    [[nodiscard]] bool isIdle() const;
    [[nodiscard]] bool isRunning() const;
    [[nodiscard]] FrameWriterStats stats() const;
    [[nodiscard]] std::string lastError() const;

private:
    struct Pending {
        std::vector<std::uint8_t> frame;
        Lane lane = Lane::Bulk;
        WriteCompletion completion;
        std::size_t bytes = 0;
    };

    struct WriteSlot {
        std::mutex mutex;
        std::condition_variable cv;
        bool done = false;
        WriteStatus status = WriteStatus::Error;
    };

    void loop();
    bool anyQueued() const;
    bool laneReady(Lane lane) const;
    bool pick(Pending* out);
    void failAllPending(std::vector<WriteCompletion>* completions);
    void invokeCompletions(std::vector<WriteCompletion>& completions, WriteStatus status);
    void notifyIdle();

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    FrameWriterConfig config_;
    IFrameSink* sink_ = nullptr;
    std::deque<Pending> queues_[kLaneCount];
    std::size_t queue_bytes_[kLaneCount]{};
    FrameWriterStats stats_;
    int credit_ = 0;
    int control_streak_ = 0;
    std::size_t rr_index_ = 0;
    std::uint8_t seq_ = 0;
    std::string last_error_;
    std::thread thread_;
    std::thread::id thread_id_{};
    bool inflight_ = false;
    bool started_ = false;
    bool running_ = false;
    bool stopping_ = false;
};

}  // namespace fennec::transport