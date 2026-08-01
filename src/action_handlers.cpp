#include <lazytmux/action_handlers.hpp>

#include <algorithm>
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

std::vector<std::string> attach_argv(const AttachSession& action, const tmux::RunConfig& config) {
    const std::vector<std::string> args{
        "attach-session",
        "-t",
        action.target ? switch_target_arg(*action.target) : std::string{action.session.as_str()},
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

Result<void> not_configured(std::string operation) {
    return std::unexpected(
        Error{ErrorKind::kInternal, std::move(operation) + " service is not configured"});
}

}  // namespace

ActionHandler::ActionHandler(AppState& state, ActionHandlerDependencies dependencies)
    : state_(&state),
      dependencies_(std::move(dependencies)),
      template_materializer_(
          [](const MaterializeTemplate&) { return not_configured("template materializer"); }),
      snapshot_restorer_([](const RestoreSnapshot&) { return not_configured("snapshot restore"); }),
      snapshot_deleter_([](const DeleteSnapshot&) { return not_configured("snapshot delete"); }) {}

void ActionHandler::set_template_materializer(TemplateMaterializer materializer) {
    template_materializer_ = std::move(materializer);
}

void ActionHandler::set_snapshot_restorer(SnapshotRestorer restorer) {
    snapshot_restorer_ = std::move(restorer);
}

void ActionHandler::set_snapshot_deleter(SnapshotDeleter deleter) {
    snapshot_deleter_ = std::move(deleter);
}

void ActionHandler::set_now_ms(std::int64_t now_ms) noexcept {
    dependencies_.now_ms = now_ms;
}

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
            } else if constexpr (std::is_same_v<T, KillSession>) {
                return handle_kill_session(concrete);
            } else if constexpr (std::is_same_v<T, NewWindow>) {
                return handle_new_window(concrete);
            } else if constexpr (std::is_same_v<T, RenameWindow>) {
                return handle_rename_window(concrete);
            } else if constexpr (std::is_same_v<T, KillWindow>) {
                return handle_kill_window(concrete);
            } else if constexpr (std::is_same_v<T, SwapWindows>) {
                return handle_swap_windows(concrete);
            } else if constexpr (std::is_same_v<T, MoveWindow>) {
                return handle_move_window(concrete);
            } else if constexpr (std::is_same_v<T, SwapPanes>) {
                auto result = tmux::swap_panes(concrete.lhs,
                                               concrete.rhs,
                                               dependencies_.tmux_runner,
                                               dependencies_.run_config);
                if (!result) {
                    return fail(std::move(result).error());
                }
                notify_info("Swapped panes", "pane");
                request_refresh();
                return {};
            } else if constexpr (std::is_same_v<T, SelectLayout>) {
                auto result = tmux::select_layout(concrete.window,
                                                  concrete.layout,
                                                  dependencies_.tmux_runner,
                                                  dependencies_.run_config);
                if (!result) {
                    return fail(std::move(result).error());
                }
                notify_info("Applied layout", "window");
                request_refresh();
                return {};
            } else if constexpr (std::is_same_v<T, SplitPane>) {
                return handle_split_pane(concrete);
            } else if constexpr (std::is_same_v<T, KillPane>) {
                return handle_kill_pane(concrete);
            } else if constexpr (std::is_same_v<T, RotatePanes>) {
                return handle_rotate_panes(concrete);
            } else if constexpr (std::is_same_v<T, BreakPane>) {
                return handle_break_pane(concrete);
            } else if constexpr (std::is_same_v<T, JoinPane>) {
                return handle_join_pane(concrete);
            } else if constexpr (std::is_same_v<T, TogglePaneZoom>) {
                return handle_toggle_pane_zoom(concrete);
            } else if constexpr (std::is_same_v<T, SendKeys>) {
                return handle_send_keys(concrete);
            } else if constexpr (std::is_same_v<T, OpenTemplatePicker>) {
                return handle_open_template_picker(concrete);
            } else if constexpr (std::is_same_v<T, MaterializeTemplate>) {
                return handle_materialize_template(concrete);
            } else if constexpr (std::is_same_v<T, RefreshSnapshots>) {
                return handle_refresh_snapshots(concrete);
            } else if constexpr (std::is_same_v<T, RestoreSnapshot>) {
                return handle_restore_snapshot(concrete);
            } else if constexpr (std::is_same_v<T, DeleteSnapshot>) {
                return handle_delete_snapshot(concrete);
            } else if constexpr (std::is_same_v<T, ConfirmAccepted>) {
                return handle_confirm_accepted(concrete);
            } else if constexpr (std::is_same_v<T, ConfirmRejected>) {
                return handle_confirm_rejected(concrete);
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
    if (confirm_exit(Action{action})) {
        return {};
    }
    return attach_session_confirmed(action);
}

bool ActionHandler::confirm_exit(const Action& action) {
    const auto decision = safety_decision(action, dependencies_.safety_context);
    if (decision.kind != SafetyDecisionKind::kConfirm) {
        return false;
    }
    auto request = make_confirmation_request(action, decision.confirmation);
    pending_actions_.require_confirmation(request);
    effects_.confirmation_request = std::move(request);
    return true;
}

Result<void> ActionHandler::attach_session_confirmed(const AttachSession& action) {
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
        .argv = attach_argv(action, dependencies_.run_config),
    };
    return {};
}

Result<void> ActionHandler::handle_switch_session(const SwitchSession& action) {
    if (confirm_exit(Action{action})) {
        return {};
    }
    return switch_session_confirmed(action);
}

Result<void> ActionHandler::switch_session_confirmed(const SwitchSession& action) {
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

Result<void> ActionHandler::handle_kill_session(const KillSession& action) {
    const Action pending{action};
    const auto decision =
        safety_decision(pending,
                        SafetyContext{
                            .tmux_ancestor_count = 0,
                            .target_session_attached = target_session_attached(action.session),
                            .current_pane = std::nullopt,
                        });
    if (decision.kind == SafetyDecisionKind::kDeny) {
        return fail(Error{ErrorKind::kInvalidInput, decision.message});
    }
    if (decision.kind == SafetyDecisionKind::kConfirm) {
        auto request = make_confirmation_request(pending, decision.confirmation);
        pending_actions_.require_confirmation(request);
        effects_.confirmation_request = std::move(request);
        return {};
    }
    return kill_session_confirmed(action);
}

Result<void> ActionHandler::handle_new_window(const NewWindow& action) {
    auto created = tmux::new_window(action.session,
                                    action.name,
                                    action.path,
                                    dependencies_.tmux_runner,
                                    dependencies_.run_config);
    if (!created.has_value()) {
        return fail(std::move(created).error());
    }

    notify_info("Created window: " + action.name, "window");
    request_refresh();
    return {};
}

Result<void> ActionHandler::handle_rename_window(const RenameWindow& action) {
    auto renamed = tmux::rename_window(
        action.window, action.name, dependencies_.tmux_runner, dependencies_.run_config);
    if (!renamed.has_value()) {
        return fail(std::move(renamed).error());
    }

    notify_info("Renamed window: " + action.name, "window");
    request_refresh();
    return {};
}

Result<void> ActionHandler::handle_kill_window(const KillWindow& action) {
    const Action pending{action};
    const auto decision = safety_decision(pending, SafetyContext{});
    if (decision.kind == SafetyDecisionKind::kDeny) {
        return fail(Error{ErrorKind::kInvalidInput, decision.message});
    }
    if (decision.kind == SafetyDecisionKind::kConfirm) {
        auto request = make_confirmation_request(pending, decision.confirmation);
        pending_actions_.require_confirmation(request);
        effects_.confirmation_request = std::move(request);
        return {};
    }
    return kill_window_confirmed(action);
}

Result<void> ActionHandler::handle_swap_windows(const SwapWindows& action) {
    auto swapped = tmux::swap_windows(
        action.lhs, action.rhs, dependencies_.tmux_runner, dependencies_.run_config);
    if (!swapped.has_value()) {
        return fail(std::move(swapped).error());
    }

    notify_info("Swapped windows", "window");
    request_refresh();
    return {};
}

Result<void> ActionHandler::handle_move_window(const MoveWindow& action) {
    auto moved = tmux::move_window(action.window,
                                   action.destination_session,
                                   dependencies_.tmux_runner,
                                   dependencies_.run_config);
    if (!moved.has_value()) {
        return fail(std::move(moved).error());
    }

    notify_info("Moved window", "window");
    request_refresh();
    return {};
}

Result<void> ActionHandler::handle_split_pane(const SplitPane& action) {
    auto split = tmux::split_pane(action.pane,
                                  action.path,
                                  action.direction,
                                  dependencies_.tmux_runner,
                                  dependencies_.run_config);
    if (!split.has_value()) {
        return fail(std::move(split).error());
    }

    notify_info("Split pane: " + std::string{action.pane.as_str()}, "pane");
    request_refresh();
    return {};
}

Result<void> ActionHandler::handle_kill_pane(const KillPane& action) {
    const Action pending{action};
    const auto decision =
        safety_decision(pending,
                        SafetyContext{
                            .tmux_ancestor_count = 0,
                            .target_session_attached = false,
                            .current_pane = dependencies_.safety_context.current_pane,
                        });
    if (decision.kind == SafetyDecisionKind::kDeny) {
        return fail(Error{ErrorKind::kInvalidInput, decision.message});
    }
    if (decision.kind == SafetyDecisionKind::kConfirm) {
        auto request = make_confirmation_request(pending, decision.confirmation);
        pending_actions_.require_confirmation(request);
        effects_.confirmation_request = std::move(request);
        return {};
    }
    return kill_pane_confirmed(action);
}

Result<void> ActionHandler::handle_rotate_panes(const RotatePanes& action) {
    auto rotated = tmux::rotate_panes(
        action.window, action.direction, dependencies_.tmux_runner, dependencies_.run_config);
    if (!rotated.has_value()) {
        return fail(std::move(rotated).error());
    }

    notify_info("Rotated panes", "pane");
    request_refresh();
    return {};
}

Result<void> ActionHandler::handle_break_pane(const BreakPane& action) {
    auto broken =
        tmux::break_pane(action.pane, dependencies_.tmux_runner, dependencies_.run_config);
    if (!broken.has_value()) {
        return fail(std::move(broken).error());
    }

    notify_info("Broke pane: " + std::string{action.pane.as_str()}, "pane");
    request_refresh();
    return {};
}

Result<void> ActionHandler::handle_join_pane(const JoinPane& action) {
    auto joined = tmux::join_pane(
        action.pane, action.destination, dependencies_.tmux_runner, dependencies_.run_config);
    if (!joined.has_value()) {
        return fail(std::move(joined).error());
    }

    notify_info("Joined pane: " + std::string{action.pane.as_str()}, "pane");
    request_refresh();
    return {};
}

Result<void> ActionHandler::handle_toggle_pane_zoom(const TogglePaneZoom& action) {
    auto toggled =
        tmux::toggle_zoom(action.pane, dependencies_.tmux_runner, dependencies_.run_config);
    if (!toggled.has_value()) {
        return fail(std::move(toggled).error());
    }

    notify_info("Toggled pane zoom", "pane");
    request_refresh();
    return {};
}

Result<void> ActionHandler::handle_send_keys(const SendKeys& action) {
    auto sent = tmux::send_keys(action.pane,
                                action.keys,
                                action.enter,
                                dependencies_.tmux_runner,
                                dependencies_.run_config);
    if (!sent.has_value()) {
        return fail(std::move(sent).error());
    }

    notify_info("Sent keys", "pane");
    return {};
}

Result<void> ActionHandler::handle_open_template_picker(const OpenTemplatePicker&) {
    effects_.popup_request = "template-picker";
    return {};
}

Result<void> ActionHandler::handle_materialize_template(const MaterializeTemplate& action) {
    auto materialized = template_materializer_(action);
    if (!materialized.has_value()) {
        return fail(std::move(materialized).error());
    }

    notify_info("Materialized template: " + std::string{action.template_name.as_str()}, "template");
    request_refresh();
    return {};
}

Result<void> ActionHandler::handle_refresh_snapshots(const RefreshSnapshots&) {
    request_refresh();
    return {};
}

Result<void> ActionHandler::handle_restore_snapshot(const RestoreSnapshot& action) {
    const Action pending{action};
    const auto decision = safety_decision(pending, SafetyContext{});
    if (decision.kind == SafetyDecisionKind::kDeny) {
        return fail(Error{ErrorKind::kInvalidInput, decision.message});
    }
    if (decision.kind == SafetyDecisionKind::kConfirm) {
        auto request = make_confirmation_request(pending, decision.confirmation);
        pending_actions_.require_confirmation(request);
        effects_.confirmation_request = std::move(request);
        return {};
    }
    return restore_snapshot_confirmed(action);
}

Result<void> ActionHandler::handle_delete_snapshot(const DeleteSnapshot& action) {
    const Action pending{action};
    const auto decision = safety_decision(pending, SafetyContext{});
    if (decision.kind == SafetyDecisionKind::kDeny) {
        return fail(Error{ErrorKind::kInvalidInput, decision.message});
    }
    if (decision.kind == SafetyDecisionKind::kConfirm) {
        auto request = make_confirmation_request(pending, decision.confirmation);
        pending_actions_.require_confirmation(request);
        effects_.confirmation_request = std::move(request);
        return {};
    }
    return delete_snapshot_confirmed(action);
}

Result<void> ActionHandler::handle_confirm_accepted(const ConfirmAccepted& action) {
    auto pending = pending_actions_.accept(action.popup_id);
    if (!pending.has_value()) {
        return {};
    }
    return handle_confirmed_action(*pending);
}

Result<void> ActionHandler::handle_confirm_rejected(const ConfirmRejected& action) {
    if (pending_actions_.reject(action.popup_id)) {
        notify_info("Canceled", "action");
    }
    return {};
}

Result<void> ActionHandler::handle_confirmed_action(const Action& action) {
    return std::visit(
        [&](const auto& concrete) -> Result<void> {
            using T = std::decay_t<decltype(concrete)>;
            if constexpr (std::is_same_v<T, AttachSession>) {
                return attach_session_confirmed(concrete);
            } else if constexpr (std::is_same_v<T, SwitchSession>) {
                return switch_session_confirmed(concrete);
            } else if constexpr (std::is_same_v<T, KillSession>) {
                return kill_session_confirmed(concrete);
            } else if constexpr (std::is_same_v<T, KillWindow>) {
                return kill_window_confirmed(concrete);
            } else if constexpr (std::is_same_v<T, KillPane>) {
                return kill_pane_confirmed(concrete);
            } else if constexpr (std::is_same_v<T, RestoreSnapshot>) {
                return restore_snapshot_confirmed(concrete);
            } else if constexpr (std::is_same_v<T, DeleteSnapshot>) {
                return delete_snapshot_confirmed(concrete);
            } else {
                return {};
            }
        },
        action);
}

Result<void> ActionHandler::kill_session_confirmed(const KillSession& action) {
    auto killed =
        tmux::kill_session(action.session, dependencies_.tmux_runner, dependencies_.run_config);
    if (!killed.has_value()) {
        return fail(std::move(killed).error());
    }

    notify_info("Killed session: " + std::string{action.session.as_str()}, "session");
    request_refresh();
    return {};
}

Result<void> ActionHandler::kill_window_confirmed(const KillWindow& action) {
    auto killed =
        tmux::kill_window(action.window, dependencies_.tmux_runner, dependencies_.run_config);
    if (!killed.has_value()) {
        return fail(std::move(killed).error());
    }

    notify_info("Killed window: " + std::string{action.window.as_str()}, "window");
    request_refresh();
    return {};
}

Result<void> ActionHandler::kill_pane_confirmed(const KillPane& action) {
    auto killed = tmux::kill_pane(action.pane, dependencies_.tmux_runner, dependencies_.run_config);
    if (!killed.has_value()) {
        return fail(std::move(killed).error());
    }

    notify_info("Killed pane: " + std::string{action.pane.as_str()}, "pane");
    request_refresh();
    return {};
}

Result<void> ActionHandler::restore_snapshot_confirmed(const RestoreSnapshot& action) {
    auto restored = snapshot_restorer_(action);
    if (!restored.has_value()) {
        return fail(std::move(restored).error());
    }

    notify_info("Started snapshot restore", "snapshot");
    request_refresh();
    return {};
}

Result<void> ActionHandler::delete_snapshot_confirmed(const DeleteSnapshot& action) {
    auto deleted = snapshot_deleter_(action);
    if (!deleted.has_value()) {
        return fail(std::move(deleted).error());
    }

    notify_info("Deleted snapshot", "snapshot");
    request_refresh();
    return {};
}

Result<void> ActionHandler::fail(Error error) {
    notify_error(error, "action-error");
    return std::unexpected(std::move(error));
}

bool ActionHandler::target_session_attached(const tmux::SessionName& session) const {
    return std::ranges::any_of(state_->sessions(), [&](const tmux::Session& current) {
        return current.name == session && current.attached;
    });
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
