#include "fennec/transport/frame_writer.h"

#include <algorithm>
#include <cstdio>
#include <utility>

#include "fennec/protocol/codec.h"

namespace fennec::transport {
namespace {

constexpr Lane kWeightCycle[7] = {Lane::Realtime,   Lane::Realtime,  Lane::Realtime,
                                  Lane::Realtime,   Lane::Interactive, Lane::Interactive,
                                  Lane::Bulk};

std::size_t lane_index(Lane lane) { return static_cast<std::size_t>(lane); }

}  // namespace

FrameWriter::FrameWriter(FrameWriterConfig config) : config_(config) {
    credit_ = config_.bulk_initial_credit;
}

FrameWriter::~FrameWriter() { stop(); }

void FrameWriter::start(IFrameSink& sink) {
    std::lock_guard lock(mutex_);
    if (started_) return;
    sink_ = &sink;
    credit_ = config_.bulk_initial_credit;
    running_ = true;
    stopping_ = false;
    started_ = true;
    thread_ = std::thread([this]() { loop(); });
}

void FrameWriter::stop() {
    std::vector<WriteCompletion> failed;
    std::thread to_join;
    {
        std::lock_guard lock(mutex_);
        if (!started_) return;
        if (stopping_ && !thread_.joinable()) return;
        stopping_ = true;
        running_ = false;
        failAllPending(&failed);
        cv_.notify_all();
        if (thread_.joinable() && thread_.get_id() != std::this_thread::get_id()) {
            to_join = std::move(thread_);
        }
    }
    invokeCompletions(failed, WriteStatus::LinkDown);
    notifyIdle();
    if (to_join.joinable()) to_join.join();
}

SendStatus FrameWriter::send(const fennec::protocol::Message& message, Lane lane,
                             WriteCompletion completion) {
    std::vector<WriteCompletion> dropped;
    SendStatus result = SendStatus::Queued;
    {
        std::lock_guard lock(mutex_);
        if (stopping_ || !running_ || sink_ == nullptr || !sink_->isOpen()) {
            result = SendStatus::LinkDown;
        } else {
            auto encoded = fennec::protocol::encode(message, seq_);
            if (!encoded.ok()) {
                last_error_ = encoded.error();
                result = SendStatus::EncodeError;
            } else {
                Pending pending;
                pending.frame = std::move(encoded.value());
                pending.bytes = pending.frame.size();
                pending.lane = lane;
                pending.completion = std::move(completion);

                const auto index = lane_index(lane);
                auto& queue = queues_[index];
                auto& lane_bytes = queue_bytes_[index];
                auto& lane_stats = stats_.lanes[index];

                switch (lane) {
                    case Lane::Control:
                        if (queue.size() >= config_.control_max_frames) {
                            ++stats_.backpressure_events;
                            result = SendStatus::Backpressured;
                        }
                        break;
                    case Lane::Realtime:
                        while (queue.size() >= config_.realtime_max_backlog) {
                            auto victim = std::move(queue.front());
                            queue.pop_front();
                            lane_bytes -= victim.bytes;
                            ++lane_stats.dropped_frames;
                            if (victim.completion) dropped.push_back(std::move(victim.completion));
                        }
                        if (queue.size() >= config_.realtime_max_frames) {
                            auto victim = std::move(queue.front());
                            queue.pop_front();
                            lane_bytes -= victim.bytes;
                            ++lane_stats.dropped_frames;
                            if (victim.completion) dropped.push_back(std::move(victim.completion));
                        }
                        break;
                    case Lane::Interactive:
                        if (queue.size() >= config_.interactive_max_frames ||
                            lane_bytes + pending.bytes > config_.interactive_max_bytes) {
                            ++stats_.busy_events;
                            result = SendStatus::Busy;
                        }
                        break;
                    case Lane::Bulk:
                        // Credit is reserved at enqueue and refilled on successful write.
                        if (credit_ <= 0 || queue.size() >= config_.bulk_max_frames ||
                            lane_bytes + pending.bytes > config_.bulk_max_bytes) {
                            ++stats_.busy_events;
                            result = SendStatus::Busy;
                        }
                        break;
                }

                if (result == SendStatus::Queued) {
                    if (lane == Lane::Bulk) --credit_;
                    lane_bytes += pending.bytes;
                    queue.push_back(std::move(pending));
                    lane_stats.queued_frames = queue.size();
                    lane_stats.queued_bytes = lane_bytes;
                    lane_stats.max_depth = std::max(lane_stats.max_depth, queue.size());
                    cv_.notify_one();
                }
            }
        }
    }
    for (auto& callback : dropped) callback(WriteStatus::Dropped);
    return result;
}

void FrameWriter::addCredit(int frames) {
    if (frames <= 0) return;
    {
        std::lock_guard lock(mutex_);
        credit_ += frames;
        cv_.notify_one();
    }
}

bool FrameWriter::flush(std::chrono::milliseconds timeout) {
    std::unique_lock lock(mutex_);
    return cv_.wait_for(lock, timeout,
                        [this]() { return !inflight_ && !anyQueued(); });
}

bool FrameWriter::isIdle() const {
    std::lock_guard lock(mutex_);
    return !inflight_ && !anyQueued();
}

bool FrameWriter::isRunning() const {
    std::lock_guard lock(mutex_);
    return running_;
}

FrameWriterStats FrameWriter::stats() const {
    std::lock_guard lock(mutex_);
    FrameWriterStats copy = stats_;
    for (int i = 0; i < kLaneCount; ++i) {
        copy.lanes[i].queued_frames = queues_[i].size();
        copy.lanes[i].queued_bytes = queue_bytes_[i];
    }
    copy.bulk_credit = credit_;
    return copy;
}

std::string FrameWriter::lastError() const {
    std::lock_guard lock(mutex_);
    return last_error_;
}

void FrameWriter::loop() {
    std::unique_lock lock(mutex_);
    thread_id_ = std::this_thread::get_id();

    for (;;) {
        if (stopping_) break;

        Pending pending;
        if (!pick(&pending)) {
            if (stopping_) break;
            cv_.wait(lock);
            continue;
        }
        inflight_ = true;
        IFrameSink* sink = sink_;
        lock.unlock();

        WriteStatus status = WriteStatus::LinkDown;
        bool timed_out = false;
        if (sink != nullptr && sink->isOpen()) {
            auto slot = std::make_shared<WriteSlot>();
            sink->writeFrame(std::move(pending.frame), [slot](WriteStatus written) {
                std::lock_guard guard(slot->mutex);
                if (slot->done) return;
                slot->status = written;
                slot->done = true;
                slot->cv.notify_all();
            });
            std::unique_lock slot_lock(slot->mutex);
            if (slot->cv.wait_for(slot_lock, config_.write_timeout,
                                  [&]() { return slot->done; })) {
                status = slot->status;
            } else {
                timed_out = true;
                status = WriteStatus::LinkDown;
            }
        }

        std::vector<WriteCompletion> extra;
        bool link_down = false;
        {
            std::lock_guard guard(mutex_);
            auto& lane_stats = stats_.lanes[lane_index(pending.lane)];
            if (status == WriteStatus::Ok) {
                ++lane_stats.sent_frames;
                lane_stats.sent_bytes += pending.bytes;
                if (pending.lane == Lane::Bulk) ++credit_;
            } else {
                ++stats_.write_errors;
                if (timed_out) ++stats_.write_timeouts;
                if (status == WriteStatus::LinkDown) {
                    running_ = false;
                    failAllPending(&extra);
                    link_down = true;
                }
            }
            inflight_ = false;
        }

        if (pending.completion) pending.completion(status);
        invokeCompletions(extra, WriteStatus::LinkDown);
        notifyIdle();

        lock.lock();
        if (link_down) break;
    }

    // Every break above leaves the loop's unique_lock held; release it before the
    // cleanup block re-acquires the (non-recursive) mutex.
    lock.unlock();
    std::vector<WriteCompletion> leftovers;
    {
        std::lock_guard guard(mutex_);
        running_ = false;
        inflight_ = false;
        failAllPending(&leftovers);
    }
    invokeCompletions(leftovers, WriteStatus::LinkDown);
    notifyIdle();
}

bool FrameWriter::anyQueued() const {
    for (const auto& queue : queues_) {
        if (!queue.empty()) return true;
    }
    return false;
}

bool FrameWriter::laneReady(Lane lane) const {
    if (queues_[lane_index(lane)].empty()) return false;
    if (lane == Lane::Bulk && credit_ <= 0) return false;
    return true;
}

bool FrameWriter::pick(Pending* out) {
    const auto take = [this, out](Lane lane) {
        const auto index = lane_index(lane);
        *out = std::move(queues_[index].front());
        queues_[index].pop_front();
        queue_bytes_[index] -= out->bytes;
        stats_.lanes[index].queued_frames = queues_[index].size();
        stats_.lanes[index].queued_bytes = queue_bytes_[index];
        return true;
    };

    if (!queues_[lane_index(Lane::Control)].empty() &&
        control_streak_ < config_.control_burst) {
        ++control_streak_;
        return take(Lane::Control);
    }

    for (int i = 0; i < 7; ++i) {
        const Lane lane = kWeightCycle[(rr_index_ + static_cast<std::size_t>(i)) % 7];
        if (!laneReady(lane)) continue;
        rr_index_ = (rr_index_ + static_cast<std::size_t>(i) + 1) % 7;
        control_streak_ = 0;
        return take(lane);
    }

    // Only control left: keep it flowing even after a full burst (no deadlock).
    if (!queues_[lane_index(Lane::Control)].empty()) {
        control_streak_ = 1;
        return take(Lane::Control);
    }
    return false;
}

void FrameWriter::failAllPending(std::vector<WriteCompletion>* completions) {
    for (int i = 0; i < kLaneCount; ++i) {
        auto& queue = queues_[i];
        while (!queue.empty()) {
            auto pending = std::move(queue.front());
            queue.pop_front();
            if (pending.completion) completions->push_back(std::move(pending.completion));
        }
        queue_bytes_[i] = 0;
        stats_.lanes[i].queued_frames = 0;
        stats_.lanes[i].queued_bytes = 0;
    }
}

void FrameWriter::invokeCompletions(std::vector<WriteCompletion>& completions,
                                    WriteStatus status) {
    for (auto& callback : completions) {
        if (callback) callback(status);
    }
    completions.clear();
}

void FrameWriter::notifyIdle() { cv_.notify_all(); }

}  // namespace fennec::transport