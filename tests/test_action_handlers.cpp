#include <lazytmux/action_handlers.hpp>

#include <expected>
#include <gtest/gtest.h>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace lazytmux::actions {
namespace {

struct RecordedCall {
    std::vector<std::string> args;
    tmux::RunConfig config;
};

struct FakeRunner {
    std::vector<RecordedCall> output_calls;
    std::vector<RecordedCall> status_calls;
    Result<std::string> next_output{std::string{}};
    Result<bool> next_status{true};

    [[nodiscard]] tmux::CommandRunner command_runner() {
        return tmux::CommandRunner{
            .run = [this](std::span<const std::string> args,
                          const tmux::RunConfig& config) -> Result<std::string> {
                output_calls.push_back(RecordedCall{
                    .args = std::vector<std::string>{args.begin(), args.end()},
                    .config = config,
                });
                return next_output;
            },
            .run_status = [this](std::span<const std::string> args,
                                 const tmux::RunConfig& config) -> Result<bool> {
                status_calls.push_back(RecordedCall{
                    .args = std::vector<std::string>{args.begin(), args.end()},
                    .config = config,
                });
                return next_status;
            },
        };
    }
};

tmux::SessionName session(std::string name = "dev") {
    return tmux::SessionName::from_validated(std::move(name));
}

tmux::Session session_row(std::string name, bool attached = false) {
    return tmux::Session{
        .id = tmux::SessionId::from_validated("$" + name),
        .name = session(std::move(name)),
        .windows = 1,
        .attached = attached,
        .last_activity_unix = 100,
    };
}

tmux::WindowId window(std::string id = "@1") {
    return tmux::WindowId::from_validated(std::move(id));
}

TEST(ActionHandlerTest, AttachSessionVerifiesExistenceAndSetsExitRequest) {
    AppState state;
    FakeRunner fake;
    tmux::RunConfig config;
    config.socket = tmux::SocketSelection::named("work");
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = config,
                              .now_ms = 100,
                          }};

    const auto result = handler.handle(Action{AttachSession{.session = session("dev")}});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_EQ(fake.status_calls.size(), 1U);
    EXPECT_EQ(fake.status_calls[0].args, (std::vector<std::string>{"has-session", "-t", "dev"}));
    ASSERT_TRUE(handler.effects().exit_request.has_value());
    EXPECT_EQ(handler.effects().exit_request->kind, ExitRequestKind::kAttachSession);
    EXPECT_EQ(handler.effects().exit_request->argv,
              (std::vector<std::string>{"tmux", "-L", "work", "attach-session", "-t", "dev"}));
}

TEST(ActionHandlerTest, AttachSessionMissingTargetPostsError) {
    AppState state;
    FakeRunner fake;
    fake.next_status = false;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 200,
                          }};

    const auto result = handler.handle(Action{AttachSession{.session = session("missing")}});

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().kind(), ErrorKind::kNotFound);
    EXPECT_FALSE(handler.effects().exit_request.has_value());
    ASSERT_EQ(handler.effects().notifications.size(), 1U);
    EXPECT_EQ(handler.effects().notifications[0].severity, ui::NotificationSeverity::kError);
    EXPECT_NE(handler.effects().notifications[0].text.find("missing"), std::string::npos);
}

TEST(ActionHandlerTest, SwitchSessionSetsExitRequestWithoutCallingTmux) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 300,
                          }};

    const auto result = handler.handle(Action{SwitchSession{.target = window("@7")}});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    EXPECT_TRUE(fake.status_calls.empty());
    ASSERT_TRUE(handler.effects().exit_request.has_value());
    EXPECT_EQ(handler.effects().exit_request->kind, ExitRequestKind::kSwitchClient);
    EXPECT_EQ(handler.effects().exit_request->argv,
              (std::vector<std::string>{"tmux", "switch-client", "-t", "@7"}));
}

TEST(ActionHandlerTest, NewSessionCallsTmuxAndRequestsRefresh) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 400,
                          }};

    const auto result = handler.handle(Action{NewSession{
        .session = session("scratch"),
        .path = "/repo",
        .detached = true,
    }});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_EQ(fake.status_calls.size(), 1U);
    EXPECT_EQ(fake.status_calls[0].args,
              (std::vector<std::string>{"new-session", "-d", "-s", "scratch", "-c", "/repo"}));
    EXPECT_TRUE(handler.effects().refresh_requested);
    EXPECT_EQ(state.capture_refresh_token(), 1U);
    ASSERT_EQ(handler.effects().notifications.size(), 1U);
    EXPECT_NE(handler.effects().notifications[0].text.find("scratch"), std::string::npos);
}

TEST(ActionHandlerTest, RenameSessionCallsTmuxAndRequestsRefresh) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 500,
                          }};

    const auto result = handler.handle(
        Action{RenameSession{.session = session("old"), .new_name = session("new")}});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_EQ(fake.status_calls.size(), 1U);
    EXPECT_EQ(fake.status_calls[0].args,
              (std::vector<std::string>{"rename-session", "-t", "old", "new"}));
    EXPECT_TRUE(handler.effects().refresh_requested);
    ASSERT_EQ(handler.effects().notifications.size(), 1U);
    EXPECT_NE(handler.effects().notifications[0].text.find("new"), std::string::npos);
}

TEST(ActionHandlerTest, DomainErrorPostsNotification) {
    AppState state;
    FakeRunner fake;
    fake.next_status = std::unexpected(Error{ErrorKind::kTimeout, "tmux timed out"});
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 600,
                          }};

    const auto result = handler.handle(Action{NewSession{
        .session = session("scratch"),
        .path = "/repo",
        .detached = true,
    }});

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().kind(), ErrorKind::kTimeout);
    ASSERT_EQ(handler.effects().notifications.size(), 1U);
    EXPECT_EQ(handler.effects().notifications[0].severity, ui::NotificationSeverity::kError);
    EXPECT_EQ(handler.effects().notifications[0].created_ms, 600);
    EXPECT_NE(handler.effects().notifications[0].text.find("tmux timed out"), std::string::npos);
}

TEST(ActionHandlerTest, KillSessionOpensConfirmationBeforeCallingTmux) {
    AppState state;
    state.replace_sessions({session_row("dev")});
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 700,
                          }};

    const auto result = handler.handle(Action{KillSession{.session = session("dev")}});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    EXPECT_TRUE(fake.status_calls.empty());
    ASSERT_TRUE(handler.effects().confirmation_request.has_value());
    EXPECT_EQ(handler.effects().confirmation_request->id, "confirm.kill_session");
    EXPECT_EQ(handler.effects().confirmation_request->pending_action,
              Action{KillSession{.session = session("dev")}});
}

TEST(ActionHandlerTest, KillAttachedSessionUsesAttachedConfirmation) {
    AppState state;
    state.replace_sessions({session_row("dev", true)});
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 800,
                          }};

    const auto result = handler.handle(Action{KillSession{.session = session("dev")}});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_TRUE(handler.effects().confirmation_request.has_value());
    EXPECT_EQ(handler.effects().confirmation_request->id, "confirm.kill_attached_session");
}

TEST(ActionHandlerTest, ConfirmRejectedDropsPendingSessionKill) {
    AppState state;
    state.replace_sessions({session_row("dev")});
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 900,
                          }};
    ASSERT_TRUE(handler.handle(Action{KillSession{.session = session("dev")}}).has_value());
    const auto request = *handler.effects().confirmation_request;
    (void)handler.take_effects();

    const auto rejected = handler.handle(Action{ConfirmRejected{.popup_id = request.id}});

    ASSERT_TRUE(rejected.has_value()) << rejected.error().display();
    EXPECT_TRUE(fake.status_calls.empty());
    ASSERT_EQ(handler.effects().notifications.size(), 1U);
    EXPECT_EQ(handler.effects().notifications[0].text, "Canceled");
}

TEST(ActionHandlerTest, ConfirmAcceptedRunsPendingSessionKill) {
    AppState state;
    state.replace_sessions({session_row("dev")});
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 1000,
                          }};
    ASSERT_TRUE(handler.handle(Action{KillSession{.session = session("dev")}}).has_value());
    const auto request = *handler.effects().confirmation_request;
    (void)handler.take_effects();

    const auto accepted = handler.handle(Action{ConfirmAccepted{.popup_id = request.id}});

    ASSERT_TRUE(accepted.has_value()) << accepted.error().display();
    ASSERT_EQ(fake.status_calls.size(), 1U);
    EXPECT_EQ(fake.status_calls[0].args, (std::vector<std::string>{"kill-session", "-t", "dev"}));
    EXPECT_TRUE(handler.effects().refresh_requested);
    ASSERT_EQ(handler.effects().notifications.size(), 1U);
    EXPECT_NE(handler.effects().notifications[0].text.find("dev"), std::string::npos);
}

TEST(ActionHandlerTest, ConfirmAcceptedSessionKillErrorPostsNotification) {
    AppState state;
    state.replace_sessions({session_row("dev")});
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 1100,
                          }};
    ASSERT_TRUE(handler.handle(Action{KillSession{.session = session("dev")}}).has_value());
    const auto request = *handler.effects().confirmation_request;
    (void)handler.take_effects();
    fake.next_status = std::unexpected(Error{ErrorKind::kTimeout, "tmux timed out"});

    const auto accepted = handler.handle(Action{ConfirmAccepted{.popup_id = request.id}});

    ASSERT_FALSE(accepted.has_value());
    EXPECT_EQ(accepted.error().kind(), ErrorKind::kTimeout);
    ASSERT_EQ(handler.effects().notifications.size(), 1U);
    EXPECT_EQ(handler.effects().notifications[0].severity, ui::NotificationSeverity::kError);
    EXPECT_NE(handler.effects().notifications[0].text.find("tmux timed out"), std::string::npos);
}

TEST(ActionHandlerTest, NewWindowCallsTmuxAndRequestsRefresh) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 1200,
                          }};

    const auto result = handler.handle(Action{NewWindow{
        .session = session("dev"),
        .name = "logs",
        .path = "/repo",
    }});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_EQ(fake.status_calls.size(), 1U);
    EXPECT_EQ(fake.status_calls[0].args,
              (std::vector<std::string>{"new-window", "-t", "dev", "-n", "logs", "-c", "/repo"}));
    EXPECT_TRUE(handler.effects().refresh_requested);
    ASSERT_EQ(handler.effects().notifications.size(), 1U);
    EXPECT_NE(handler.effects().notifications[0].text.find("logs"), std::string::npos);
}

TEST(ActionHandlerTest, RenameWindowCallsTmuxAndRequestsRefresh) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 1300,
                          }};

    const auto result =
        handler.handle(Action{RenameWindow{.window = window("@7"), .name = "server"}});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_EQ(fake.status_calls.size(), 1U);
    EXPECT_EQ(fake.status_calls[0].args,
              (std::vector<std::string>{"rename-window", "-t", "@7", "server"}));
    EXPECT_TRUE(handler.effects().refresh_requested);
}

TEST(ActionHandlerTest, SwapWindowsCallsTmuxAndRequestsRefresh) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 1400,
                          }};

    const auto result =
        handler.handle(Action{SwapWindows{.lhs = window("@7"), .rhs = window("@8")}});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_EQ(fake.status_calls.size(), 1U);
    EXPECT_EQ(fake.status_calls[0].args,
              (std::vector<std::string>{"swap-window", "-s", "@7", "-t", "@8"}));
    EXPECT_TRUE(handler.effects().refresh_requested);
}

TEST(ActionHandlerTest, MoveWindowCallsTmuxAndRequestsRefresh) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 1500,
                          }};

    const auto result = handler.handle(Action{MoveWindow{
        .window = window("@7"),
        .destination_session = session("ops"),
    }});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_EQ(fake.status_calls.size(), 1U);
    EXPECT_EQ(fake.status_calls[0].args,
              (std::vector<std::string>{"move-window", "-s", "@7", "-t", "ops:"}));
    EXPECT_TRUE(handler.effects().refresh_requested);
}

TEST(ActionHandlerTest, KillWindowOpensConfirmationBeforeCallingTmux) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 1600,
                          }};

    const auto result = handler.handle(Action{KillWindow{.window = window("@7")}});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    EXPECT_TRUE(fake.status_calls.empty());
    ASSERT_TRUE(handler.effects().confirmation_request.has_value());
    EXPECT_EQ(handler.effects().confirmation_request->id, "confirm.kill_window");
}

TEST(ActionHandlerTest, ConfirmAcceptedRunsPendingWindowKill) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 1700,
                          }};
    ASSERT_TRUE(handler.handle(Action{KillWindow{.window = window("@7")}}).has_value());
    const auto request = *handler.effects().confirmation_request;
    (void)handler.take_effects();

    const auto accepted = handler.handle(Action{ConfirmAccepted{.popup_id = request.id}});

    ASSERT_TRUE(accepted.has_value()) << accepted.error().display();
    ASSERT_EQ(fake.status_calls.size(), 1U);
    EXPECT_EQ(fake.status_calls[0].args, (std::vector<std::string>{"kill-window", "-t", "@7"}));
    EXPECT_TRUE(handler.effects().refresh_requested);
}

}  // namespace
}  // namespace lazytmux::actions
