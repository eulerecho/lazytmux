#pragma once

#include <lazytmux/app_state.hpp>
#include <lazytmux/error.hpp>
#include <lazytmux/tmux/commands.hpp>

#include <cstddef>
#include <cstdint>
#include <ftxui/dom/elements.hpp>
#include <optional>
#include <string>

/// @file
/// @brief Main pane-capture view.

namespace lazytmux::views {

struct MainViewConfig {
    std::size_t max_capture_bytes{4U * 1024U * 1024U};
    std::optional<tmux::PaneId> current_pane;
};

class MainView {
public:
    explicit MainView(AppState& state,
                      tmux::CommandRunner runner = tmux::default_command_runner(),
                      tmux::RunConfig run_config = {},
                      MainViewConfig view_config = {});

    [[nodiscard]] Result<void> refresh();
    [[nodiscard]] ftxui::Element render(bool focused) const;
    [[nodiscard]] ftxui::Element render_body() const;
    [[nodiscard]] std::uint32_t capture_count() const noexcept;

private:
    struct CacheEntry {
        tmux::PaneId pane;
        std::uint64_t refresh_token{};
        std::string content;
    };

    [[nodiscard]] bool cache_valid() const;
    [[nodiscard]] bool selected_is_current_pane() const;
    [[nodiscard]] ftxui::Element render_content() const;

    AppState* state_;
    tmux::CommandRunner runner_;
    tmux::RunConfig run_config_;
    MainViewConfig view_config_;
    std::optional<CacheEntry> cache_;
    std::uint32_t capture_count_{};
};

}  // namespace lazytmux::views
