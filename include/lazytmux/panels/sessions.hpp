#pragma once

#include <lazytmux/app_state.hpp>
#include <lazytmux/error.hpp>
#include <lazytmux/frecency.hpp>
#include <lazytmux/tmux/commands.hpp>
#include <lazytmux/ui/action.hpp>
#include <lazytmux/ui/keybinds.hpp>
#include <lazytmux/ui/panel.hpp>

#include <ftxui/dom/elements.hpp>
#include <optional>
#include <vector>

/// @file
/// @brief Tmux sessions list panel.

namespace lazytmux::panels {

class SessionsPanel {
public:
    explicit SessionsPanel(AppState& state,
                           tmux::CommandRunner runner = tmux::default_command_runner(),
                           tmux::RunConfig config = {});

    void set_frecency_index(frecency::Index index, std::int64_t now);

    [[nodiscard]] Result<void> refresh();
    [[nodiscard]] std::optional<ui::Action> handle_key(const ui::Key& key);
    [[nodiscard]] ftxui::Element render(bool focused) const;
    [[nodiscard]] ftxui::Element render_body(bool focused) const;
    [[nodiscard]] std::vector<ui::FilteredItem<tmux::Session>> visible_sessions() const;

private:
    void repair_selection();
    [[nodiscard]] bool move_selection(int delta, bool wrap);
    [[nodiscard]] bool jump_selection(bool last);

    AppState* state_;
    tmux::CommandRunner runner_;
    tmux::RunConfig config_;
    std::optional<frecency::Index> frecency_index_;
    std::int64_t frecency_now_{};
};

}  // namespace lazytmux::panels
