#pragma once

#include <lazytmux/app.hpp>
#include <lazytmux/error.hpp>
#include <lazytmux/exec.hpp>
#include <lazytmux/tmux/run.hpp>

#include <functional>

/// @file
/// @brief Interactive TUI runtime entrypoint.

namespace lazytmux::tui {

/// @brief Runtime dependencies for the interactive application.
struct Dependencies {
    /// @brief Dependencies used to assemble the app.
    AppDependencies app;

    /// @brief Replace the process when the app hands off to tmux.
    exec::ReplaceProcess replace_process;

    /// @brief Run the UI loop. Injected in tests.
    std::function<Result<void>(App&)> loop;
};

/// @brief Build production TUI dependencies for one tmux socket selection.
/// @param socket tmux socket selected by CLI flags.
/// @return Runtime dependencies backed by tmux, config, and FTXUI.
[[nodiscard]] Dependencies default_dependencies(const tmux::SocketSelection& socket);

/// @brief Launch the interactive TUI with production dependencies.
/// @param socket tmux socket selected by CLI flags.
/// @return Process exit status when the TUI exits normally.
/// @return Error when the initial refresh, event loop, or handoff fails.
[[nodiscard]] Result<int> run(const tmux::SocketSelection& socket);

/// @brief Launch the interactive TUI with injected dependencies.
/// @param dependencies Runtime dependencies.
/// @return Process exit status when the TUI exits normally.
/// @return Error when the initial refresh, event loop, or handoff fails.
[[nodiscard]] Result<int> run(Dependencies dependencies);

}  // namespace lazytmux::tui
