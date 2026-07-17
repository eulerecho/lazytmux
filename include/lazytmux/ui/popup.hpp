#pragma once

#include <lazytmux/ui/action.hpp>
#include <lazytmux/ui/keybinds.hpp>
#include <lazytmux/ui/theme.hpp>

#include <ftxui/dom/elements.hpp>
#include <optional>
#include <string>

/// @file
/// @brief Common contracts for built-in popup state machines.

namespace lazytmux::ui {

struct PopupSizing {
    int width{64};
    int height{14};
};

struct PopupConfig {
    std::string id;
    std::string title;
    bool cancel_enabled{true};
    std::optional<Action> cancel_action;
    PopupSizing sizing{};
    config::Theme theme{};
};

struct PopupResult {
    bool handled{};
    bool should_close{};
    std::optional<Action> action;

    [[nodiscard]] static PopupResult unhandled();
    [[nodiscard]] static PopupResult handled_only();
    [[nodiscard]] static PopupResult close();
    [[nodiscard]] static PopupResult emit(Action action, bool close_popup = true);
};

class PopupState {
public:
    explicit PopupState(PopupConfig config);

    [[nodiscard]] const std::string& id() const noexcept;
    [[nodiscard]] const std::string& title() const noexcept;
    [[nodiscard]] PopupSizing sizing() const noexcept;
    [[nodiscard]] const config::Theme& theme() const noexcept;
    [[nodiscard]] bool closed() const noexcept;

    [[nodiscard]] PopupResult close();
    [[nodiscard]] PopupResult cancel();
    [[nodiscard]] PopupResult submit(Action action);
    [[nodiscard]] PopupResult handle_common_key(const Key& key);

    [[nodiscard]] ftxui::Element render_frame(ftxui::Element body, bool focused) const;

private:
    PopupConfig config_;
    bool closed_{};
};

}  // namespace lazytmux::ui
