#pragma once

#include <lazytmux/ui/action.hpp>
#include <lazytmux/ui/focus.hpp>
#include <lazytmux/ui/ftxui_key.hpp>
#include <lazytmux/ui/keybinds.hpp>
#include <lazytmux/ui/notifications.hpp>
#include <lazytmux/ui/popup.hpp>

#include <cstdint>
#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <functional>
#include <optional>
#include <string>
#include <vector>

/// @file
/// @brief Minimal FTXUI app shell primitives.

namespace lazytmux::ui {

inline constexpr int kDefaultMinWidth = 100;
inline constexpr int kDefaultMinHeight = 30;

using PanelRenderer = std::function<ftxui::Element(bool focused)>;
using KeyHandler = std::function<std::optional<Action>(const Key&)>;
using PopupKeyHandler = std::function<PopupResult(const Key&)>;

struct RenderedPanel {
    PanelId id;
    bool focused{};
    ftxui::Element element;
};

using PanelLayoutRenderer = std::function<ftxui::Element(std::vector<RenderedPanel>)>;

struct PanelSpec {
    PanelId id;
    PanelRenderer render;
    KeyHandler handle_key;
};

struct PopupSpec {
    std::string id;
    PanelRenderer render;
    PopupKeyHandler handle_key;
};

class App {
public:
    App();

    void register_panel(PanelSpec panel);
    void register_popup(PopupSpec popup);
    void set_panel_layout(PanelLayoutRenderer layout);
    void set_theme(config::Theme theme);
    /// @brief Set the minimum renderable dimensions for an application's layout.
    void set_minimum_size(int width, int height);

    [[nodiscard]] bool open_popup(const std::string& id);
    [[nodiscard]] bool close_popup(const std::string& id);
    [[nodiscard]] bool close_top_popup();

    [[nodiscard]] bool handle_event(const ftxui::Event& event, std::int64_t now_ms);
    [[nodiscard]] bool handle_key(const Key& key, std::int64_t now_ms);
    void tick(std::int64_t now_ms);

    [[nodiscard]] ftxui::Element render(int width, int height) const;

    [[nodiscard]] KeyMap& keymap() noexcept;
    [[nodiscard]] Dispatcher& dispatcher() noexcept;
    [[nodiscard]] NotificationStore& notifications() noexcept;
    [[nodiscard]] FocusOrder& focus() noexcept;
    [[nodiscard]] const FocusOrder& focus() const noexcept;

    [[nodiscard]] bool quit_requested() const noexcept;
    [[nodiscard]] std::optional<std::string> top_popup() const;

private:
    [[nodiscard]] KeyScope active_scope() const;
    [[nodiscard]] PanelSpec* focused_panel();
    [[nodiscard]] const PanelSpec* focused_panel() const;
    [[nodiscard]] PopupSpec* popup_by_id(const std::string& id);
    [[nodiscard]] const PopupSpec* popup_by_id(const std::string& id) const;
    [[nodiscard]] ftxui::Element render_too_small(int width, int height) const;
    [[nodiscard]] ftxui::Element render_panels() const;
    [[nodiscard]] ftxui::Element render_default_panels(std::vector<RenderedPanel> panels) const;
    [[nodiscard]] ftxui::Element render_notifications() const;

    std::vector<PanelSpec> panels_;
    std::vector<PopupSpec> popups_;
    PanelLayoutRenderer panel_layout_;
    std::vector<std::string> popup_stack_;
    FocusOrder focus_;
    KeyMap keymap_;
    InputDecoder input_decoder_;
    Dispatcher dispatcher_;
    NotificationStore notifications_;
    config::Theme theme_{};
    bool quit_requested_{};
    std::int64_t last_event_time_ms_{};
    int min_width_{kDefaultMinWidth};
    int min_height_{kDefaultMinHeight};
};

}  // namespace lazytmux::ui
