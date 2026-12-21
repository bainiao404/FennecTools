// Phone→PC microphone port (M5, MIC_*). Implementations own decode/render threading;
// callbacks may arrive on any thread and must be marshalled by the consumer.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace fennec::domain {

struct MicStreamConfig {
    std::uint8_t codec = 1;
    std::uint32_t sample_rate = 0;
    std::uint8_t channels = 0;
    std::uint16_t bitrate_kbps = 0;
    std::vector<std::uint8_t> asc;
};

class IMicStreamPort {
public:
    using StatCallback =
        std::function<void(std::uint16_t buffered_ms, std::uint16_t underruns,
                           std::uint16_t dropped_frames)>;
    using StopCallback = std::function<void(std::uint8_t reason, std::string error)>;
    using ConflictProbe = std::function<bool(const std::string& render_endpoint_id)>;

    virtual ~IMicStreamPort() = default;

    virtual void setStatCallback(StatCallback callback) = 0;
    virtual void setStopCallback(StopCallback callback) = 0;
    // Returns true when another stream (audio mirror/driver) currently captures the
    // given render endpoint, which would loop the phone's own microphone back.
    virtual void setConflictProbe(ConflictProbe probe) = 0;

    [[nodiscard]] virtual bool available() const = 0;
    [[nodiscard]] virtual bool streaming() const = 0;
    [[nodiscard]] virtual std::string renderEndpointId() const = 0;

    virtual void request(bool on) = 0;
    virtual void configure(const MicStreamConfig& config) = 0;
    virtual void data(std::vector<std::uint8_t> aac) = 0;
    // Local stop (session end / request off): sends no MIC_STOP.
    virtual void stop() = 0;
};

}  // namespace fennec::domain