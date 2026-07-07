#pragma once

#include <lazytmux/action_guards.hpp>
#include <lazytmux/actions.hpp>
#include <lazytmux/app_state.hpp>
#include <lazytmux/error.hpp>
#include <lazytmux/tmux/commands.hpp>
#include <lazytmux/ui/notifications.hpp>

#include <cstdint>
#include <functional>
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
    std::optional<ConfirmationRequest> confirmation_request;
    std::optional<std::string> popup_request;
    std::vector<ui::NotificationRequest> notifications;
    bool refresh_requested{};
};

struct ActionHandlerDependencies {
    tmux::CommandRunner tmux_runner{tmux::default_command_runner()};
    tmux::RunConfig run_config;
    std::int64_t now_ms{};
    /// @brief Runtime nesting depth and the pane hosting this process.
    SafetyContext safety_context{};
};

class ActionHandler {
public:
    using TemplateMaterializer = std::function<Result<void>(const MaterializeTemplate&)>;
    using SnapshotRestorer = std::function<Result<void>(const RestoreSnapshot&)>;
    using SnapshotDeleter = std::function<Result<void>(const DeleteSnapshot&)>;

    explicit ActionHandler(AppState& state, ActionHandlerDependencies dependencies = {});

    void set_template_materializer(TemplateMaterializer materializer);
    void set_snapshot_restorer(SnapshotRestorer restorer);
    void set_snapshot_deleter(SnapshotDeleter deleter);
    void set_now_ms(std::int64_t now_ms) noexcept;

    [[nodiscard]] Result<void> handle(const Action& action);

    [[nodiscard]] const HandlerEffects& effects() const noexcept;
    [[nodiscard]] HandlerEffects take_effects();

private:
    [[nodiscard]] Result<void> handle_attach_session(const AttachSession& action);
    [[nodiscard]] Result<void> handle_switch_session(const SwitchSession& action);
    [[nodiscard]] Result<void> handle_new_session(const NewSession& action);
    [[nodiscard]] Result<void> handle_rename_session(const RenameSession& action);
    [[nodiscard]] Result<void> handle_kill_session(const KillSession& action);
    [[nodiscard]] Result<void> handle_new_window(const NewWindow& action);
    [[nodiscard]] Result<void> handle_rename_window(const RenameWindow& action);
    [[nodiscard]] Result<void> handle_kill_window(const KillWindow& action);
    [[nodiscard]] Result<void> handle_swap_windows(const SwapWindows& action);
    [[nodiscard]] Result<void> handle_move_window(const MoveWindow& action);
    [[nodiscard]] Result<void> handle_split_pane(const SplitPane& action);
    [[nodiscard]] Result<void> handle_kill_pane(const KillPane& action);
    [[nodiscard]] Result<void> handle_rotate_panes(const RotatePanes& action);
    [[nodiscard]] Result<void> handle_break_pane(const BreakPane& action);
    [[nodiscard]] Result<void> handle_join_pane(const JoinPane& action);
    [[nodiscard]] Result<void> handle_toggle_pane_zoom(const TogglePaneZoom& action);
    [[nodiscard]] Result<void> handle_send_keys(const SendKeys& action);
    [[nodiscard]] Result<void> handle_open_template_picker(const OpenTemplatePicker& action);
    [[nodiscard]] Result<void> handle_materialize_template(const MaterializeTemplate& action);
    [[nodiscard]] Result<void> handle_refresh_snapshots(const RefreshSnapshots& action);
    [[nodiscard]] Result<void> handle_restore_snapshot(const RestoreSnapshot& action);
    [[nodiscard]] Result<void> handle_delete_snapshot(const DeleteSnapshot& action);
    [[nodiscard]] Result<void> handle_confirm_accepted(const ConfirmAccepted& action);
    [[nodiscard]] Result<void> handle_confirm_rejected(const ConfirmRejected& action);
    [[nodiscard]] Result<void> handle_confirmed_action(const Action& action);
    [[nodiscard]] bool confirm_exit(const Action& action);
    [[nodiscard]] Result<void> attach_session_confirmed(const AttachSession& action);
    [[nodiscard]] Result<void> switch_session_confirmed(const SwitchSession& action);
    [[nodiscard]] Result<void> kill_session_confirmed(const KillSession& action);
    [[nodiscard]] Result<void> kill_window_confirmed(const KillWindow& action);
    [[nodiscard]] Result<void> kill_pane_confirmed(const KillPane& action);
    [[nodiscard]] Result<void> restore_snapshot_confirmed(const RestoreSnapshot& action);
    [[nodiscard]] Result<void> delete_snapshot_confirmed(const DeleteSnapshot& action);

    [[nodiscard]] Result<void> fail(Error error);
    [[nodiscard]] bool target_session_attached(const tmux::SessionName& session) const;
    void notify_info(std::string text, std::string tag);
    void notify_error(const Error& error, std::string tag);
    void request_refresh() noexcept;

    AppState* state_;
    ActionHandlerDependencies dependencies_;
    HandlerEffects effects_;
    PendingActionStore pending_actions_;
    TemplateMaterializer template_materializer_;
    SnapshotRestorer snapshot_restorer_;
    SnapshotDeleter snapshot_deleter_;
};

}  // namespace lazytmux::actions
