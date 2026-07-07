#include <lazytmux/action_guards.hpp>

#include <filesystem>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <utility>

namespace lazytmux::actions {
namespace {

tmux::SessionName session(std::string name = "dev") {
    return tmux::SessionName::from_validated(std::move(name));
}

tmux::WindowId window(std::string id = "@1") {
    return tmux::WindowId::from_validated(std::move(id));
}

tmux::PaneId pane(std::string id = "%1") {
    return tmux::PaneId::from_validated(std::move(id));
}

TEST(ActionGuardTest, NestedAttachAndSwitchRequireConfirmation) {
    const SafetyContext nested{
        .tmux_ancestor_count = 2,
        .target_session_attached = false,
        .current_pane = std::nullopt,
    };

    const auto attach = safety_decision(Action{AttachSession{.session = session()}}, nested);
    EXPECT_EQ(attach.kind, SafetyDecisionKind::kConfirm);
    EXPECT_EQ(attach.confirmation, ConfirmationKind::kNestedTmuxAttach);

    const auto sw = safety_decision(Action{SwitchSession{.target = window()}}, nested);
    EXPECT_EQ(sw.kind, SafetyDecisionKind::kConfirm);
    EXPECT_EQ(sw.confirmation, ConfirmationKind::kNestedTmuxSwitch);
}

TEST(ActionGuardTest, AttachAndSwitchOutsideTmuxAreAllowed) {
    const SafetyContext outside{};

    EXPECT_EQ(safety_decision(Action{AttachSession{.session = session()}}, outside).kind,
              SafetyDecisionKind::kAllow);
    EXPECT_EQ(safety_decision(Action{SwitchSession{.target = pane("%2")}}, outside).kind,
              SafetyDecisionKind::kAllow);
}

TEST(ActionGuardTest, DestructiveActionsRequireConfirmation) {
    const SafetyContext context{
        .tmux_ancestor_count = 0,
        .target_session_attached = false,
        .current_pane = pane("%9"),
    };

    EXPECT_TRUE(is_destructive(Action{KillSession{.session = session()}}));
    EXPECT_TRUE(is_destructive(Action{KillWindow{.window = window()}}));
    EXPECT_TRUE(is_destructive(Action{KillPane{.pane = pane("%2")}}));
    EXPECT_TRUE(is_destructive(Action{RestoreSnapshot{.path = "/tmp/snapshot.txt"}}));
    EXPECT_TRUE(is_destructive(Action{DeleteSnapshot{.path = "/tmp/snapshot.txt"}}));
    EXPECT_FALSE(is_destructive(Action{Refresh{}}));

    EXPECT_EQ(safety_decision(Action{KillWindow{.window = window()}}, context).confirmation,
              ConfirmationKind::kKillWindow);
    EXPECT_EQ(safety_decision(Action{KillPane{.pane = pane("%2")}}, context).confirmation,
              ConfirmationKind::kKillPane);
    EXPECT_EQ(
        safety_decision(Action{RestoreSnapshot{.path = "/tmp/snapshot.txt"}}, context).confirmation,
        ConfirmationKind::kRestoreSnapshot);
    EXPECT_EQ(
        safety_decision(Action{DeleteSnapshot{.path = "/tmp/snapshot.txt"}}, context).confirmation,
        ConfirmationKind::kDeleteSnapshot);
}

TEST(ActionGuardTest, AttachedSessionKillUsesStrongerConfirmation) {
    const Action action{KillSession{.session = session()}};

    const auto detached = safety_decision(action,
                                          SafetyContext{
                                              .tmux_ancestor_count = 0,
                                              .target_session_attached = false,
                                              .current_pane = std::nullopt,
                                          });
    EXPECT_EQ(detached.kind, SafetyDecisionKind::kConfirm);
    EXPECT_EQ(detached.confirmation, ConfirmationKind::kKillSession);

    const auto attached = safety_decision(action,
                                          SafetyContext{
                                              .tmux_ancestor_count = 0,
                                              .target_session_attached = true,
                                              .current_pane = std::nullopt,
                                          });
    EXPECT_EQ(attached.kind, SafetyDecisionKind::kConfirm);
    EXPECT_EQ(attached.confirmation, ConfirmationKind::kKillAttachedSession);
}

TEST(ActionGuardTest, SelfPaneKillIsDenied) {
    const Action action{KillPane{.pane = pane("%7")}};

    const auto decision = safety_decision(action,
                                          SafetyContext{
                                              .tmux_ancestor_count = 0,
                                              .target_session_attached = false,
                                              .current_pane = pane("%7"),
                                          });

    EXPECT_EQ(decision.kind, SafetyDecisionKind::kDeny);
    EXPECT_EQ(decision.confirmation, ConfirmationKind::kNone);
    EXPECT_NE(decision.message.find("Refusing to kill"), std::string::npos);
}

TEST(ActionGuardTest, ConfirmationRequestCarriesStableMetadata) {
    const Action action{KillSession{.session = session("dev")}};

    const auto request = make_confirmation_request(action, ConfirmationKind::kKillAttachedSession);

    EXPECT_EQ(request.kind, ConfirmationKind::kKillAttachedSession);
    EXPECT_EQ(request.id, "confirm.kill_attached_session");
    EXPECT_EQ(request.title, "Kill attached session");
    EXPECT_NE(request.message.find("attached clients"), std::string::npos);
    EXPECT_EQ(request.pending_action, action);
    EXPECT_EQ(confirmation_kind_name(ConfirmationKind::kKillAttachedSession),
              "kill_attached_session");
}

TEST(ActionGuardTest, PendingActionStoreResumesExactActionOnAccept) {
    PendingActionStore store;
    const Action action{DeleteSnapshot{.path = std::filesystem::path{"/tmp/snapshot.txt"}}};
    const auto request = make_confirmation_request(action, ConfirmationKind::kDeleteSnapshot);

    store.require_confirmation(request);
    const auto resumed = store.accept(request.id);

    ASSERT_TRUE(resumed.has_value());
    EXPECT_EQ(*resumed, action);
    EXPECT_FALSE(store.pending().has_value());
}

TEST(ActionGuardTest, PendingActionStoreRejectDropsAction) {
    PendingActionStore store;
    const Action action{KillWindow{.window = window()}};
    const auto request = make_confirmation_request(action, ConfirmationKind::kKillWindow);

    store.require_confirmation(request);

    EXPECT_TRUE(store.reject(request.id));
    EXPECT_FALSE(store.pending().has_value());
}

TEST(ActionGuardTest, PendingActionStoreIgnoresMismatchedConfirmId) {
    PendingActionStore store;
    const Action action{KillPane{.pane = pane("%2")}};
    const auto request = make_confirmation_request(action, ConfirmationKind::kKillPane);

    store.require_confirmation(request);

    EXPECT_FALSE(store.accept("confirm.other").has_value());
    ASSERT_TRUE(store.pending().has_value());
    EXPECT_FALSE(store.reject("confirm.other"));
    EXPECT_TRUE(store.pending().has_value());
}

}  // namespace
}  // namespace lazytmux::actions
