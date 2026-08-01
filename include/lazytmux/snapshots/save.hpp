#pragma once

#include <lazytmux/error.hpp>
#include <lazytmux/tmux/commands.hpp>

#include <filesystem>
#include <vector>

namespace lazytmux::snapshots {

/// @brief Locate a readable tmux-resurrect save script in the usual plugin directories.
/// @param candidates Explicit candidate paths; empty selects standard user paths.
/// @return The first readable script, or a not-found error.
[[nodiscard]] Result<std::filesystem::path> locate_save_script(
    const std::vector<std::filesystem::path>& candidates = {});

/// @brief Save the selected server using a directly supervised resurrect script.
/// @param runner Runner used to resolve the selected server's socket.
/// @param config Server and cancellation token; script timeout is 120 seconds.
/// @param candidates Optional explicit save script paths.
/// @return Success only after the script exits zero without stderr.
/// @note Cancellation kills the script process group. A partial snapshot can remain.
[[nodiscard]] Result<void> save_snapshot(const tmux::CommandRunner& runner,
                                         tmux::RunConfig config,
                                         const std::vector<std::filesystem::path>& candidates = {});

}  // namespace lazytmux::snapshots
