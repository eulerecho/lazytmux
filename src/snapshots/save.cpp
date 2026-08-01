#include <lazytmux/snapshots/save.hpp>

#include <cstdlib>
#include <format>
#include <fstream>

namespace lazytmux::snapshots {

Result<std::filesystem::path> locate_save_script(
    const std::vector<std::filesystem::path>& candidates) {
    auto paths = candidates;
    if (paths.empty()) {
        if (const char* home = std::getenv("HOME"); home != nullptr) {
            for (const auto* plugins :
                 {".tmux/plugins", ".config/tmux/plugins", ".local/share/tmux/plugins"}) {
                paths.push_back(std::filesystem::path{home} / plugins /
                                "tmux-resurrect/scripts/save.sh");
            }
        }
    }
    for (const auto& path : paths) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(path, ec) && std::ifstream{path}.good()) {
            return path;
        }
    }
    return std::unexpected(
        Error{ErrorKind::kNotFound, "tmux-resurrect save script not found or unreadable"});
}

Result<void> save_snapshot(const tmux::CommandRunner& runner,
                           tmux::RunConfig config,
                           const std::vector<std::filesystem::path>& candidates) {
    auto script = locate_save_script(candidates);
    if (!script) {
        return std::unexpected(std::move(script).error());
    }
    const std::vector<std::string> args{"display-message", "-p", "#{socket_path}"};
    auto socket = runner.run(args, config);
    if (!socket) {
        return std::unexpected(std::move(socket).error());
    }
    while (!socket->empty() && (socket->back() == '\n' || socket->back() == '\r')) {
        socket->pop_back();
    }
    if (socket->empty()) {
        return std::unexpected(
            Error{ErrorKind::kInvalidInput, "tmux returned an empty socket path"});
    }
    const std::vector<std::string> argv{
        "/usr/bin/env", "TMUX=" + *socket + ",0,0", "TMUX_PANE=", "/bin/bash", script->string()};
    config.command_options.timeout = std::chrono::seconds{120};
    auto result = io::run_command(argv, config.command_options);
    if (!result) {
        return std::unexpected(Error{result.error().kind(),
                                     "Save did not complete; a partial snapshot may remain. " +
                                         std::string{result.error().message()}});
    }
    if (result->exit_code != 0 || !result->stderr_text.empty()) {
        return std::unexpected(Error{ErrorKind::kExternalCommandFailure,
                                     std::format("Save script reported an error (exit {}): {}",
                                                 result->exit_code,
                                                 result->stderr_text)});
    }
    return {};
}

}  // namespace lazytmux::snapshots
