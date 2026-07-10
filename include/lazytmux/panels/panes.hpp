#pragma once

#include <lazytmux/app_state.hpp>
#include <lazytmux/error.hpp>
#include <lazytmux/tmux/commands.hpp>
#include <lazytmux/ui/action.hpp>
#include <lazytmux/ui/keybinds.hpp>
#include <lazytmux/ui/panel.hpp>

#include <ftxui/dom/elements.hpp>
#include <optional>
#include <vector>

/// @file
/// @brief Panes list panel for the selected tmux window.

namespace lazytmux::panels {

class PanesPanel {
public:
    explicit PanesPanel(AppState& state,
                        tmux::CommandRunner runner = tmux::default_command_runner(),
                        tmux::RunConfig config = {});

    [[nodiscard]] Result<void> refresh();
    [[nodiscard]] std::optional<ui::Action> handle_key(const ui::Key& key);
    [[nodiscard]] ftxui::Element render(bool focused) const;
    [[nodiscard]] ftxui::Element render_body(bool focused) const;
    [[nodiscard]] std::vector<ui::FilteredItem<tmux::Pane>> visible_panes() const;

private:
    void repair_selection();
    [[nodiscard]] bool move_selection(int delta, bool wrap);
    [[nodiscard]] bool jump_selection(bool last);

    AppState* state_;
    tmux::CommandRunner runner_;
    tmux::RunConfig config_;
};

}  // namespace lazytmux::panels
