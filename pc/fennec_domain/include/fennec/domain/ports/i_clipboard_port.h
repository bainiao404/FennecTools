// Clipboard text/image port for the domain layer (plan v2 §5.5, M2 text slice + M4 images).
// Implementations own their platform threading; callbacks may arrive on any thread and
// must be marshalled by the consumer (Session posts to CoreExecutor).
#pragma once

#include <functional>
#include <optional>
#include <string>

namespace fennec::domain {

class IClipboardPort {
public:
    using TextCallback = std::function<void(std::string utf8)>;
    using ImageCallback = std::function<void(std::string png)>;
    using ReadyCallback = std::function<void(bool ok, std::string error)>;
    using ReadCallback = std::function<void(std::optional<std::string> utf8)>;
    using ReadImageCallback = std::function<void(std::optional<std::string> png)>;
    using WriteCallback = std::function<void(bool ok)>;

    virtual ~IClipboardPort() = default;

    // Callbacks should be set before start().
    virtual void setTextChangedCallback(TextCallback callback) = 0;
    virtual void setImageChangedCallback(ImageCallback callback) = 0;
    virtual void setReadyCallback(ReadyCallback callback) = 0;

    virtual void start() = 0;
    virtual void stop() = 0;

    // Schedules a clipboard write; never blocks the caller. The optional callback is
    // invoked on the port's worker thread after the write (used by paste: write → Ctrl+V).
    virtual void writeText(std::string utf8, WriteCallback done = {}) = 0;
    virtual void writeImage(std::string png, WriteCallback done = {}) = 0;

    // One-shot reads; callback receives nullopt when the clipboard holds no such content.
    virtual void readText(ReadCallback callback) = 0;
    virtual void readImage(ReadImageCallback callback) = 0;
};

}  // namespace fennec::domain