// Type-indexed frame router for fennec::protocol::Message variants. Register one
// handler per alternative; dispatch is O(1) by variant index. Unregistered
// alternatives (including Unknown) are ignored.
#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <type_traits>
#include <utility>
#include <variant>

#include "fennec/protocol/messages.h"

namespace fennec::domain {

class FrameRouter {
public:
    using Handler = std::function<void(const fennec::protocol::Message&)>;

    template <typename T, typename F>
    void on(F&& handler) {
        handlers_[indexOf<T>()] =
            [handler = std::forward<F>(handler)](const fennec::protocol::Message& message) {
                handler(std::get<T>(message));
            };
    }

    template <typename T>
    void onRaw(Handler handler) {
        handlers_[indexOf<T>()] = std::move(handler);
    }

    void dispatch(const fennec::protocol::Message& message) const {
        const auto index = message.index();
        if (index < handlers_.size() && handlers_[index]) handlers_[index](message);
    }

private:
    template <typename T, std::size_t I = 0>
    static constexpr std::size_t indexOf() {
        if constexpr (I >= std::variant_size_v<fennec::protocol::Message>) {
            return std::variant_size_v<fennec::protocol::Message>;
        } else if constexpr (std::is_same_v<
                                 std::variant_alternative_t<I, fennec::protocol::Message>, T>) {
            return I;
        } else {
            return indexOf<T, I + 1>();
        }
    }

    std::array<Handler, std::variant_size_v<fennec::protocol::Message>> handlers_{};
};

}  // namespace fennec::domain