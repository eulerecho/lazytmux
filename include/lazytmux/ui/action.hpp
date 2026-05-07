#pragma once

#include <array>
#include <cstddef>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

/// @file
/// @brief Typed UI actions and dispatch.

namespace lazytmux::ui {

struct Quit {};
struct FocusNext {};
struct FocusPrevious {};
struct Refresh {};

struct OpenPopup {
    std::string id;
};

struct ClosePopup {
    std::string id;
};

struct ShowNotification {
    std::string tag;
    std::string message;
};

using Action =
    std::variant<Quit, FocusNext, FocusPrevious, Refresh, OpenPopup, ClosePopup, ShowNotification>;

namespace detail {

template <typename T, typename Variant>
struct VariantIndex;

template <typename T, typename... Rest>
struct VariantIndex<T, std::variant<T, Rest...>> : std::integral_constant<std::size_t, 0> {};

template <typename T, typename First, typename... Rest>
struct VariantIndex<T, std::variant<First, Rest...>>
    : std::integral_constant<std::size_t, 1 + VariantIndex<T, std::variant<Rest...>>::value> {};

template <typename T>
inline constexpr std::size_t kActionIndex = VariantIndex<T, Action>::value;

}  // namespace detail

/// @brief Dispatch table for typed UI actions.
///
/// Missing handlers are no-ops. Handlers may enqueue follow-up
/// actions; the dispatcher drains those actions after the current
/// handler returns.
class Dispatcher {
public:
    template <typename T>
    using HandlerFor = std::function<void(const T&)>;

    template <typename T>
    void on(HandlerFor<T> handler) {
        handlers_[detail::kActionIndex<T>] = [handler = std::move(handler)](const Action& action) {
            handler(std::get<T>(action));
        };
    }

    /// @brief Dispatch one action and any follow-up actions enqueued by handlers.
    void dispatch(Action action);

    /// @brief Queue a follow-up action.
    void enqueue(Action action);

private:
    using Handler = std::function<void(const Action&)>;

    void drain();

    std::array<std::optional<Handler>, std::variant_size_v<Action>> handlers_;
    std::deque<Action> pending_;
    bool dispatching_{};
};

}  // namespace lazytmux::ui
