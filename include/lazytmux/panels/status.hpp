#pragma once

#include <lazytmux/app_state.hpp>
#include <lazytmux/error.hpp>
#include <lazytmux/tmux/commands.hpp>
#include <lazytmux/ui/action.hpp>
#include <lazytmux/ui/keybinds.hpp>

#include <ftxui/dom/elements.hpp>
#include <optional>

/// @file
/// @brief Status/server/client information panel.

namespace lazytmux::panels {

enum class StatusTab {
    kServer,
    kClients,
};

class StatusPanel {
public:
    explicit StatusPanel(AppState& state,
                         tmux::CommandRunner runner = tmux::default_command_runner(),
                         tmux::RunConfig config = {});

    [[nodiscard]] Result<void> refresh();
    [[nodiscard]] std::optional<ui::Action> handle_key(const ui::Key& key);
    [[nodiscard]] ftxui::Element render(bool focused) const;

    [[nodiscard]] StatusTab tab() const noexcept;
    void set_tab(StatusTab tab) noexcept;

private:
    [[nodiscard]] ftxui::Element render_server() const;
    [[nodiscard]] ftxui::Element render_clients() const;

    AppState* state_;
    tmux::CommandRunner runner_;
    tmux::RunConfig config_;
    StatusTab tab_{StatusTab::kServer};
};

}  // namespace lazytmux::panels
