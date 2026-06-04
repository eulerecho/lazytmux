#include <lazytmux/action_handlers.hpp>

#include <expected>
#include <span>
#include <type_traits>
#include <utility>
#include <variant>

namespace lazytmux::actions {
namespace {

std::string switch_target_arg(const tmux::SwitchTarget& target) {
    return std::visit([](const auto& value) { return std::string{value.as_str()}; }, target);
}

std::vector<std::string> attach_argv(const tmux::SessionName& session,
                                     const tmux::RunConfig& config) {
    const std::vector<std::string> args{
        "attach-session",
        "-t",
        std::string{session.as_str()},
    };
    return tmux::argv_for(args, config);
}

std::vector<std::string> switch_argv(const tmux::SwitchTarget& target,
                                     const tmux::RunConfig& config) {
    const std::vector<std::string> args{
        "switch-client",
        "-t",
        switch_target_arg(target),
    };
    return tmux::argv_for(args, config);
}

}  // namespace

ActionHandler::ActionHandler(AppState& state, ActionHandlerDependencies dependencies)
    : state_(&state), dependencies_(std::move(dependencies)) {}

Result<void> ActionHandler::handle(const Action& action) {
    return std::visit(
        [&](const auto& concrete) -> Result<void> {
            using T = std::decay_t<decltype(concrete)>;
            if constexpr (std::is_same_v<T, AttachSession>) {
                return handle_attach_session(concrete);
            } else if constexpr (std::is_same_v<T, SwitchSession>) {
                return handle_switch_session(concrete);
            } else if constexpr (std::is_same_v<T, NewSession>) {
                return handle_new_session(concrete);
            } else if constexpr (std::is_same_v<T, RenameSession>) {
                return handle_rename_session(concrete);
            } else {
                return {};
            }
        },
        action);
}

const HandlerEffects& ActionHandler::effects() const noexcept {
    return effects_;
}

HandlerEffects ActionHandler::take_effects() {
    auto effects = std::move(effects_);
    effects_ = {};
    return effects;
}

Result<void> ActionHandler::handle_attach_session(const AttachSession& action) {
    auto exists =
        tmux::session_exists(action.session, dependencies_.tmux_runner, dependencies_.run_config);
    if (!exists.has_value()) {
        return fail(std::move(exists).error());
    }
    if (!*exists) {
        return fail(Error{ErrorKind::kNotFound,
                          "session not found: " + std::string{action.session.as_str()}});
    }

    effects_.exit_request = ExitRequest{
        .kind = ExitRequestKind::kAttachSession,
        .argv = attach_argv(action.session, dependencies_.run_config),
    };
    return {};
}

Result<void> ActionHandler::handle_switch_session(const SwitchSession& action) {
    effects_.exit_request = ExitRequest{
        .kind = ExitRequestKind::kSwitchClient,
        .argv = switch_argv(action.target, dependencies_.run_config),
    };
    return {};
}

Result<void> ActionHandler::handle_new_session(const NewSession& action) {
    auto created = tmux::new_session(action.session,
                                     action.path,
                                     action.detached,
                                     dependencies_.tmux_runner,
                                     dependencies_.run_config);
    if (!created.has_value()) {
        return fail(std::move(created).error());
    }

    notify_info("Created session: " + std::string{action.session.as_str()}, "session");
    request_refresh();
    return {};
}

Result<void> ActionHandler::handle_rename_session(const RenameSession& action) {
    auto renamed = tmux::rename_session(
        action.session, action.new_name, dependencies_.tmux_runner, dependencies_.run_config);
    if (!renamed.has_value()) {
        return fail(std::move(renamed).error());
    }

    notify_info("Renamed session: " + std::string{action.new_name.as_str()}, "session");
    request_refresh();
    return {};
}

Result<void> ActionHandler::fail(Error error) {
    notify_error(error, "action-error");
    return std::unexpected(std::move(error));
}

void ActionHandler::notify_info(std::string text, std::string tag) {
    effects_.notifications.push_back(ui::NotificationRequest{
        .text = std::move(text),
        .severity = ui::NotificationSeverity::kInfo,
        .created_ms = dependencies_.now_ms,
        .ttl_ms = 3000,
        .tag = std::move(tag),
    });
}

void ActionHandler::notify_error(const Error& error, std::string tag) {
    effects_.notifications.push_back(ui::NotificationRequest{
        .text = std::string{error.message()},
        .severity = ui::NotificationSeverity::kError,
        .created_ms = dependencies_.now_ms,
        .ttl_ms = 6000,
        .tag = std::move(tag),
    });
}

void ActionHandler::request_refresh() noexcept {
    effects_.refresh_requested = true;
    state_->bump_capture_refresh_token();
}

}  // namespace lazytmux::actions
