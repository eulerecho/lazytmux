#include <lazytmux/cmdmode/action.hpp>
#include <lazytmux/cmdmode/parse.hpp>

#include <algorithm>
#include <array>
#include <filesystem>

namespace lazytmux::cmdmode {
namespace {

constexpr std::array<std::string_view, 21> kNames{
    "attach",       "attach-session", "break-pane",     "join-pane",     "kill-pane",
    "kill-session", "kill-window",    "move-window",    "new-session",   "new-window",
    "quit",         "refresh",        "rename-session", "rename-window", "rotate-window",
    "save",         "select-pane",    "select-window",  "split-window",  "swap-window",
    "switch-client"};

Result<actions::Action> invalid(std::string message) {
    return std::unexpected(Error{ErrorKind::kInvalidInput, std::move(message)});
}

}  // namespace

std::span<const std::string_view> action_commands() {
    return kNames;
}

Result<actions::Action> parse_action(std::string_view input, const AppState& state) {
    using namespace actions;
    auto parsed = tokenize(input);
    if (!parsed || parsed->empty()) {
        return invalid("Enter one command with balanced quotes");
    }
    auto args = std::move(*parsed);
    const auto command = args.front();
    args.erase(args.begin());
    if (std::ranges::find(kNames, command) == kNames.end()) {
        return invalid("Unsupported command: " + command + ". Tab lists supported commands");
    }
    const auto target_flag = std::ranges::find(args, "-t");
    if (target_flag != args.end()) {
        if (target_flag != args.begin() || args.size() < 2) {
            return invalid("Use -t TARGET before other arguments");
        }
        args.erase(target_flag);
    }
    for (const auto& arg : args) {
        if (arg.starts_with('-') && !(command == "split-window" && (arg == "-h" || arg == "-v"))) {
            return invalid("Unsupported option: " + arg);
        }
        if (arg == ";" || arg == "\\;" || arg.find('\0') != std::string::npos) {
            return invalid("Command sequences are not supported");
        }
    }
    const auto count = args.size();
    if (count == 0) {
        if (command == "quit") {
            return Quit{};
        }
        if (command == "refresh") {
            return Refresh{};
        }
        if (command == "save") {
            return SaveSnapshot{};
        }
    }
    if (count == 1) {
        if (command == "attach" || command == "attach-session" || command == "kill-session") {
            auto session = tmux::SessionName::make(args[0]);
            if (!session) {
                return invalid(std::string{session.error().message()});
            }
            if (command == "kill-session") {
                return KillSession{*session};
            }
            return AttachSession{*session};
        }
        if (command == "switch-client") {
            if (args[0].starts_with('@')) {
                auto id = tmux::WindowId::make(args[0]);
                if (id) {
                    return SwitchSession{*id};
                }
            } else if (args[0].starts_with('%')) {
                auto id = tmux::PaneId::make(args[0]);
                if (id) {
                    return SwitchSession{*id};
                }
            } else {
                auto id = tmux::SessionName::make(args[0]);
                if (id) {
                    return SwitchSession{*id};
                }
            }
            return invalid("Invalid switch target");
        }
        if (command == "kill-window" || command == "select-window") {
            auto id = tmux::WindowId::make(args[0]);
            if (!id) {
                return invalid(std::string{id.error().message()});
            }
            if (command == "kill-window") {
                return KillWindow{*id};
            }
            return SwitchSession{*id};
        }
        if (command == "kill-pane" || command == "select-pane" || command == "break-pane") {
            auto id = tmux::PaneId::make(args[0]);
            if (!id) {
                return invalid(std::string{id.error().message()});
            }
            if (command == "kill-pane") {
                return KillPane{*id};
            }
            if (command == "break-pane") {
                return BreakPane{*id};
            }
            return SwitchSession{*id};
        }
    }
    if (count == 2) {
        if (command == "rename-session") {
            auto old_name = tmux::SessionName::make(args[0]);
            auto new_name = tmux::SessionName::make(args[1]);
            if (old_name && new_name) {
                return RenameSession{*old_name, *new_name};
            }
            return invalid("Invalid session name");
        }
        if (command == "rename-window") {
            auto id = tmux::WindowId::make(args[0]);
            if (id && !args[1].empty()) {
                return RenameWindow{*id, args[1]};
            }
            return invalid("Expected a window id and new name");
        }
        if (command == "move-window") {
            auto id = tmux::WindowId::make(args[0]);
            auto session = tmux::SessionName::make(args[1]);
            if (id && session) {
                return MoveWindow{*id, *session};
            }
            return invalid("Expected a window id and destination session");
        }
        if (command == "join-pane") {
            auto pane = tmux::PaneId::make(args[0]);
            auto window = tmux::WindowId::make(args[1]);
            if (pane && window) {
                return JoinPane{*pane, *window};
            }
            return invalid("Expected a pane id and destination window id");
        }
        if (command == "swap-window") {
            auto lhs = tmux::WindowId::make(args[0]);
            auto rhs = tmux::WindowId::make(args[1]);
            if (lhs && rhs) {
                return SwapWindows{*lhs, *rhs};
            }
            return invalid("Expected two window ids");
        }
    }
    if (command == "rotate-window" && count >= 1 && count <= 2) {
        auto id = tmux::WindowId::make(args[0]);
        if (!id || (count == 2 && args[1] != "up" && args[1] != "down")) {
            return invalid("Usage: rotate-window WINDOW [up|down]");
        }
        return RotatePanes{*id,
                           count == 2 && args[1] == "up" ? tmux::RotateDirection::kUp
                                                         : tmux::RotateDirection::kDown};
    }
    if ((command == "new-session" || command == "new-window") && count >= 1 && count <= 2) {
        std::error_code ec;
        auto path = count == 2 ? std::filesystem::path{args[1]} : std::filesystem::current_path(ec);
        if (ec || !std::filesystem::is_directory(path, ec)) {
            return invalid("Working directory does not exist");
        }
        if (command == "new-window") {
            if (!state.selected_session()) {
                return invalid("Select a session first");
            }
            return NewWindow{*state.selected_session(), args[0], path};
        }
        auto name = tmux::SessionName::make(args[0]);
        if (!name) {
            return invalid(std::string{name.error().message()});
        }
        return NewSession{*name, path, true};
    }
    if (command == "split-window" && count <= 1) {
        if (!state.selected_pane()) {
            return invalid("Select a pane first");
        }
        if (count == 1 && args[0] != "-h" && args[0] != "-v") {
            return invalid("Usage: split-window [-h|-v]");
        }
        return SplitSelectedPane{count == 1 && args[0] == "-v" ? tmux::SplitDirection::kVertical
                                                               : tmux::SplitDirection::kHorizontal};
    }
    return invalid("Wrong arguments for " + command);
}

}  // namespace lazytmux::cmdmode
