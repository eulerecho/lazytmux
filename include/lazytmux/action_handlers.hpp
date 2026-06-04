#pragma once

#include <lazytmux/actions.hpp>
#include <lazytmux/app_state.hpp>
#include <lazytmux/error.hpp>
#include <lazytmux/tmux/commands.hpp>
#include <lazytmux/ui/notifications.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

/// @file
/// @brief Action handlers that bridge TUI actions to domain operations.

namespace lazytmux::actions {

enum class ExitRequestKind {
    kAttachSession,
    kSwitchClient,
};

struct ExitRequest {
    ExitRequestKind kind;
    std::vector<std::string> argv;

    bool operator==(const ExitRequest&) const = default;
};

struct HandlerEffects {
    std::optional<ExitRequest> exit_request;
    std::vector<ui::NotificationRequest> notifications;
    bool refresh_requested{};
};

struct ActionHandlerDependencies {
    tmux::CommandRunner tmux_runner{tmux::default_command_runner()};
    tmux::RunConfig run_config;
    std::int64_t now_ms{};
};

class ActionHandler {
public:
    explicit ActionHandler(AppState& state, ActionHandlerDependencies dependencies = {});

    [[nodiscard]] Result<void> handle(const Action& action);

    [[nodiscard]] const HandlerEffects& effects() const noexcept;
    [[nodiscard]] HandlerEffects take_effects();

private:
    [[nodiscard]] Result<void> handle_attach_session(const AttachSession& action);
    [[nodiscard]] Result<void> handle_switch_session(const SwitchSession& action);
    [[nodiscard]] Result<void> handle_new_session(const NewSession& action);
    [[nodiscard]] Result<void> handle_rename_session(const RenameSession& action);

    [[nodiscard]] Result<void> fail(Error error);
    void notify_info(std::string text, std::string tag);
    void notify_error(const Error& error, std::string tag);
    void request_refresh() noexcept;

    AppState* state_;
    ActionHandlerDependencies dependencies_;
    HandlerEffects effects_;
};

}  // namespace lazytmux::actions
