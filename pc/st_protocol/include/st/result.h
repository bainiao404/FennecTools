// Minimal Result<T, Error> used at module boundaries (no exceptions across layers).
#pragma once

#include <optional>
#include <string>
#include <utility>

namespace st {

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

    T& value() & { return *value_; }
    const T& value() const& { return *value_; }
    T&& value() && { return std::move(*value_); }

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

}  // namespace st