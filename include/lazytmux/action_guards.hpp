#pragma once

#include <lazytmux/actions.hpp>
#include <lazytmux/tmux/ids.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

/// @file
/// @brief Pure safety gates for application actions.

namespace lazytmux::actions {

enum class ConfirmationKind {
    kNone,
    kNestedTmuxAttach,
    kNestedTmuxSwitch,
    kKillSession,
    kKillAttachedSession,
    kKillWindow,
    kKillPane,
    kRestoreSnapshot,
    kDeleteSnapshot,
};

enum class SafetyDecisionKind {
    kAllow,
    kConfirm,
    kDeny,
};

struct SafetyContext {
    std::uint32_t tmux_ancestor_count{};
    bool target_session_attached{};
    std::optional<tmux::PaneId> current_pane;
};

struct SafetyDecision {
    SafetyDecisionKind kind{SafetyDecisionKind::kAllow};
    ConfirmationKind confirmation{ConfirmationKind::kNone};
    std::string message;

    bool operator==(const SafetyDecision&) const = default;
};

struct ConfirmationRequest {
    ConfirmationKind kind{ConfirmationKind::kNone};
    std::string id;
    std::string title;
    std::string message;
    Action pending_action;

    bool operator==(const ConfirmationRequest&) const = default;
};

[[nodiscard]] bool is_destructive(const Action& action);
[[nodiscard]] SafetyDecision safety_decision(const Action& action, const SafetyContext& context);

[[nodiscard]] std::string_view confirmation_kind_name(ConfirmationKind kind);
[[nodiscard]] ConfirmationRequest make_confirmation_request(const Action& action,
                                                            ConfirmationKind kind);

class PendingActionStore {
public:
    void require_confirmation(ConfirmationRequest request);
    [[nodiscard]] const std::optional<ConfirmationRequest>& pending() const noexcept;
    [[nodiscard]] std::optional<Action> accept(std::string_view id);
    [[nodiscard]] bool reject(std::string_view id);
    void clear() noexcept;

private:
    std::optional<ConfirmationRequest> pending_;
};

}  // namespace lazytmux::actions
