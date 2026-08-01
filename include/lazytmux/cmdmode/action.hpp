#pragma once

#include <lazytmux/actions.hpp>
#include <lazytmux/app_state.hpp>

#include <span>
#include <string_view>

namespace lazytmux::cmdmode {

/// @brief Command names accepted by the guarded TUI command prompt.
[[nodiscard]] std::span<const std::string_view> action_commands();

/// @brief Parse one command into the same typed action used by panel shortcuts.
/// @param input Command with quoted positional arguments; a single -t target is also accepted.
/// @param state Current selection supplies defaults for creation and split commands.
/// @return A typed action or an input error; no command is executed here.
/// @note Only the listed commands are accepted. Shell and tmux command sequences are unsupported.
[[nodiscard]] Result<actions::Action> parse_action(std::string_view input, const AppState& state);

}  // namespace lazytmux::cmdmode
