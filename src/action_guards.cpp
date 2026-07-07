#include <lazytmux/action_guards.hpp>

#include <utility>

namespace lazytmux::actions {
namespace {

SafetyDecision allow() {
    return SafetyDecision{};
}

SafetyDecision confirm(ConfirmationKind kind) {
    return SafetyDecision{
        .kind = SafetyDecisionKind::kConfirm,
        .confirmation = kind,
        .message = std::string{confirmation_kind_name(kind)},
    };
}

SafetyDecision deny(std::string message) {
    return SafetyDecision{
        .kind = SafetyDecisionKind::kDeny,
        .confirmation = ConfirmationKind::kNone,
        .message = std::move(message),
    };
}

std::string confirmation_title(ConfirmationKind kind) {
    switch (kind) {
        case ConfirmationKind::kNone:
            return "Confirm";
        case ConfirmationKind::kNestedTmuxAttach:
            return "Attach from tmux";
        case ConfirmationKind::kNestedTmuxSwitch:
            return "Switch from tmux";
        case ConfirmationKind::kKillSession:
            return "Kill session";
        case ConfirmationKind::kKillAttachedSession:
            return "Kill attached session";
        case ConfirmationKind::kKillWindow:
            return "Kill window";
        case ConfirmationKind::kKillPane:
            return "Kill pane";
        case ConfirmationKind::kRestoreSnapshot:
            return "Restore snapshot";
        case ConfirmationKind::kDeleteSnapshot:
            return "Delete snapshot";
    }
    return "Confirm";
}

std::string confirmation_message(ConfirmationKind kind) {
    switch (kind) {
        case ConfirmationKind::kNone:
            return "Continue?";
        case ConfirmationKind::kNestedTmuxAttach:
            return "Attaching while already inside tmux can nest clients. Continue?";
        case ConfirmationKind::kNestedTmuxSwitch:
            return "Switching while already inside tmux can move the current client. Continue?";
        case ConfirmationKind::kKillSession:
            return "Kill this session?";
        case ConfirmationKind::kKillAttachedSession:
            return "This session has attached clients. Kill it anyway?";
        case ConfirmationKind::kKillWindow:
            return "Kill this window?";
        case ConfirmationKind::kKillPane:
            return "Kill this pane?";
        case ConfirmationKind::kRestoreSnapshot:
            return "Restore this snapshot?";
        case ConfirmationKind::kDeleteSnapshot:
            return "Delete this snapshot?";
    }
    return "Continue?";
}

bool is_nested_tmux(const SafetyContext& context) {
    return context.tmux_ancestor_count >= 2;
}

}  // namespace

bool is_destructive(const Action& action) {
    return std::holds_alternative<KillSession>(action) ||
           std::holds_alternative<KillWindow>(action) || std::holds_alternative<KillPane>(action) ||
           std::holds_alternative<RestoreSnapshot>(action) ||
           std::holds_alternative<DeleteSnapshot>(action);
}

SafetyDecision safety_decision(const Action& action, const SafetyContext& context) {
    if (std::holds_alternative<AttachSession>(action) && is_nested_tmux(context)) {
        return confirm(ConfirmationKind::kNestedTmuxAttach);
    }
    if (std::holds_alternative<SwitchSession>(action) && is_nested_tmux(context)) {
        return confirm(ConfirmationKind::kNestedTmuxSwitch);
    }
    if (std::holds_alternative<KillSession>(action)) {
        if (context.target_session_attached) {
            return confirm(ConfirmationKind::kKillAttachedSession);
        }
        return confirm(ConfirmationKind::kKillSession);
    }
    if (std::holds_alternative<KillWindow>(action)) {
        return confirm(ConfirmationKind::kKillWindow);
    }
    if (const auto* kill = std::get_if<KillPane>(&action); kill != nullptr) {
        if (context.current_pane.has_value() && *context.current_pane == kill->pane) {
            return deny("Refusing to kill the pane running lazytmux");
        }
        return confirm(ConfirmationKind::kKillPane);
    }
    if (std::holds_alternative<RestoreSnapshot>(action)) {
        return confirm(ConfirmationKind::kRestoreSnapshot);
    }
    if (std::holds_alternative<DeleteSnapshot>(action)) {
        return confirm(ConfirmationKind::kDeleteSnapshot);
    }
    return allow();
}

std::string_view confirmation_kind_name(ConfirmationKind kind) {
    switch (kind) {
        case ConfirmationKind::kNone:
            return "none";
        case ConfirmationKind::kNestedTmuxAttach:
            return "nested_tmux_attach";
        case ConfirmationKind::kNestedTmuxSwitch:
            return "nested_tmux_switch";
        case ConfirmationKind::kKillSession:
            return "kill_session";
        case ConfirmationKind::kKillAttachedSession:
            return "kill_attached_session";
        case ConfirmationKind::kKillWindow:
            return "kill_window";
        case ConfirmationKind::kKillPane:
            return "kill_pane";
        case ConfirmationKind::kRestoreSnapshot:
            return "restore_snapshot";
        case ConfirmationKind::kDeleteSnapshot:
            return "delete_snapshot";
    }
    return "unknown";
}

ConfirmationRequest make_confirmation_request(const Action& action, ConfirmationKind kind) {
    return ConfirmationRequest{
        .kind = kind,
        .id = "confirm." + std::string{confirmation_kind_name(kind)},
        .title = confirmation_title(kind),
        .message = confirmation_message(kind),
        .pending_action = action,
    };
}

void PendingActionStore::require_confirmation(ConfirmationRequest request) {
    pending_ = std::move(request);
}

const std::optional<ConfirmationRequest>& PendingActionStore::pending() const noexcept {
    return pending_;
}

std::optional<Action> PendingActionStore::accept(std::string_view id) {
    if (!pending_.has_value() || pending_->id != id) {
        return std::nullopt;
    }
    auto action = std::move(pending_->pending_action);
    pending_.reset();
    return action;
}

bool PendingActionStore::reject(std::string_view id) {
    if (!pending_.has_value() || pending_->id != id) {
        return false;
    }
    pending_.reset();
    return true;
}

void PendingActionStore::clear() noexcept {
    pending_.reset();
}

}  // namespace lazytmux::actions
