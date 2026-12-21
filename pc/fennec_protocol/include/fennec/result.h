// Minimal Result<T, Error> used at module boundaries (no exceptions across layers).
#pragma once

#include <cassert>
#include <optional>
#include <string>
#include <utility>

namespace fennec {

struct Error {
    std::string message;
};

template <class T>
class Result {
public:
    Result(T value) : value_(std::move(value)) {}
    Result(Error error) : error_(std::move(error.message)) {}

    [[nodiscard]] bool ok() const noexcept { return value_.has_value(); }
    explicit operator bool() const noexcept { return ok(); }

    // Callers must check ok()/operator bool first. Debug builds fail fast instead of
    // dereferencing an empty optional; release builds keep the old zero-cost path.
    T& value() & {
        assert(value_.has_value() && "Result::value() called when !ok()");
        return *value_;
    }
    const T& value() const& {
        assert(value_.has_value() && "Result::value() called when !ok()");
        return *value_;
    }
    T&& value() && {
        assert(value_.has_value() && "Result::value() called when !ok()");
        return std::move(*value_);
    }

    const std::string& error() const& { return error_; }

private:
    std::optional<T> value_;
    std::string error_;
};

template <>
class Result<void> {
public:
    Result() = default;
    Result(Error error) : error_(std::move(error.message)) {}

    [[nodiscard]] bool ok() const noexcept { return error_.empty(); }
    explicit operator bool() const noexcept { return ok(); }
    const std::string& error() const& { return error_; }

private:
    std::string error_;
};

inline Error make_error(std::string message) { return Error{std::move(message)}; }

}  // namespace fennec