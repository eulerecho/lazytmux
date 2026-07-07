#include <lazytmux/action_handlers.hpp>

#include <expected>
#include <filesystem>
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

tmux::PaneId pane(std::string id = "%1") {
    return tmux::PaneId::from_validated(std::move(id));
}

tmux::Pane pane_row(std::string id, std::string window_id = "@1") {
    return tmux::Pane{
        .window_id = window(std::move(window_id)),
        .index = 0,
        .id = pane(std::move(id)),
        .command = "nvim",
        .current_path = "/repo",
        .active = false,
    };
}

tmux::TemplateName template_name(std::string name = "rails") {
    return tmux::TemplateName::from_validated(std::move(name));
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

TEST(ActionHandlerTest, SplitPaneCallsTmuxAndRequestsRefresh) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 1800,
                          }};

    const auto result = handler.handle(Action{SplitPane{
        .pane = pane("%7"),
        .path = "/repo",
        .direction = tmux::SplitDirection::kVertical,
    }});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_EQ(fake.status_calls.size(), 1U);
    EXPECT_EQ(fake.status_calls[0].args,
              (std::vector<std::string>{"split-window", "-v", "-t", "%7", "-c", "/repo"}));
    EXPECT_TRUE(handler.effects().refresh_requested);
}

TEST(ActionHandlerTest, PaneMutationsCallTmuxAndRequestRefresh) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 1900,
                          }};

    ASSERT_TRUE(handler
                    .handle(Action{RotatePanes{
                        .window = window("@7"),
                        .direction = tmux::RotateDirection::kUp,
                    }})
                    .has_value());
    EXPECT_EQ(fake.status_calls.back().args,
              (std::vector<std::string>{"rotate-window", "-U", "-t", "@7"}));

    ASSERT_TRUE(handler.handle(Action{BreakPane{.pane = pane("%7")}}).has_value());
    EXPECT_EQ(fake.status_calls.back().args, (std::vector<std::string>{"break-pane", "-t", "%7"}));

    ASSERT_TRUE(handler
                    .handle(Action{JoinPane{
                        .pane = pane("%7"),
                        .destination = window("@8"),
                    }})
                    .has_value());
    EXPECT_EQ(fake.status_calls.back().args,
              (std::vector<std::string>{"join-pane", "-s", "%7", "-t", "@8"}));

    ASSERT_TRUE(handler.handle(Action{TogglePaneZoom{.pane = pane("%7")}}).has_value());
    EXPECT_EQ(fake.status_calls.back().args,
              (std::vector<std::string>{"resize-pane", "-Z", "-t", "%7"}));
    EXPECT_TRUE(handler.effects().refresh_requested);
}

TEST(ActionHandlerTest, SendKeysCallsTmuxWithoutRefresh) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 2000,
                          }};

    const auto result = handler.handle(Action{SendKeys{
        .pane = pane("%7"),
        .keys = "make test",
        .enter = tmux::SendEnter::kYes,
    }});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_EQ(fake.status_calls.size(), 1U);
    EXPECT_EQ(fake.status_calls[0].args,
              (std::vector<std::string>{"send-keys", "-t", "%7", "--", "make test", "Enter"}));
    EXPECT_FALSE(handler.effects().refresh_requested);
}

TEST(ActionHandlerTest, KillPaneOpensConfirmationBeforeCallingTmux) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 2100,
                          }};

    const auto result = handler.handle(Action{KillPane{.pane = pane("%7")}});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    EXPECT_TRUE(fake.status_calls.empty());
    ASSERT_TRUE(handler.effects().confirmation_request.has_value());
    EXPECT_EQ(handler.effects().confirmation_request->id, "confirm.kill_pane");
}

TEST(ActionHandlerTest, KillHostingPaneIsDeniedEvenWhenAnotherPaneIsSelected) {
    AppState state;
    state.replace_panes({pane_row("%8")});
    ASSERT_TRUE(state.select_pane(pane("%8")));
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 2200,
                              .safety_context = {.current_pane = pane("%7")},
                          }};

    const auto result = handler.handle(Action{KillPane{.pane = pane("%7")}});

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().kind(), ErrorKind::kInvalidInput);
    EXPECT_TRUE(fake.status_calls.empty());
    ASSERT_EQ(handler.effects().notifications.size(), 1U);
    EXPECT_NE(handler.effects().notifications[0].text.find("Refusing"), std::string::npos);
}

TEST(ActionHandlerTest, ConfirmAcceptedRunsPendingPaneKill) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 2300,
                          }};
    ASSERT_TRUE(handler.handle(Action{KillPane{.pane = pane("%7")}}).has_value());
    const auto request = *handler.effects().confirmation_request;
    (void)handler.take_effects();

    const auto accepted = handler.handle(Action{ConfirmAccepted{.popup_id = request.id}});

    ASSERT_TRUE(accepted.has_value()) << accepted.error().display();
    ASSERT_EQ(fake.status_calls.size(), 1U);
    EXPECT_EQ(fake.status_calls[0].args, (std::vector<std::string>{"kill-pane", "-t", "%7"}));
    EXPECT_TRUE(handler.effects().refresh_requested);
}

TEST(ActionHandlerTest, OpenTemplatePickerRequestsPopup) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 2400,
                          }};

    const auto result = handler.handle(Action{OpenTemplatePicker{}});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_TRUE(handler.effects().popup_request.has_value());
    EXPECT_EQ(*handler.effects().popup_request, "template-picker");
}

TEST(ActionHandlerTest, MaterializeTemplateUsesInjectedServiceAndRequestsRefresh) {
    AppState state;
    FakeRunner fake;
    std::vector<MaterializeTemplate> calls;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 2500,
                          }};
    handler.set_template_materializer([&](const MaterializeTemplate& action) -> Result<void> {
        calls.push_back(action);
        return {};
    });

    const auto result = handler.handle(Action{MaterializeTemplate{
        .session = session("work"),
        .template_name = template_name("rails"),
        .path = "/repo",
    }});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_EQ(calls.size(), 1U);
    EXPECT_EQ(calls[0].session.as_str(), "work");
    EXPECT_EQ(calls[0].template_name.as_str(), "rails");
    EXPECT_TRUE(handler.effects().refresh_requested);
}

TEST(ActionHandlerTest, RefreshSnapshotsRequestsRefresh) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 2600,
                          }};

    const auto result = handler.handle(Action{RefreshSnapshots{}});

    ASSERT_TRUE(result.has_value()) << result.error().display();
    EXPECT_TRUE(handler.effects().refresh_requested);
}

TEST(ActionHandlerTest, RestoreSnapshotConfirmsThenUsesInjectedService) {
    AppState state;
    FakeRunner fake;
    std::vector<std::filesystem::path> calls;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 2700,
                          }};
    handler.set_snapshot_restorer([&](const RestoreSnapshot& action) -> Result<void> {
        calls.push_back(action.path);
        return {};
    });

    ASSERT_TRUE(handler.handle(Action{RestoreSnapshot{.path = "/tmp/snapshot.txt"}}).has_value());
    const auto request = *handler.effects().confirmation_request;
    EXPECT_EQ(request.id, "confirm.restore_snapshot");
    (void)handler.take_effects();

    const auto accepted = handler.handle(Action{ConfirmAccepted{.popup_id = request.id}});

    ASSERT_TRUE(accepted.has_value()) << accepted.error().display();
    ASSERT_EQ(calls.size(), 1U);
    EXPECT_EQ(calls[0], std::filesystem::path{"/tmp/snapshot.txt"});
    EXPECT_TRUE(handler.effects().refresh_requested);
}

TEST(ActionHandlerTest, DeleteSnapshotConfirmsThenUsesInjectedService) {
    AppState state;
    FakeRunner fake;
    std::vector<std::filesystem::path> calls;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 2800,
                          }};
    handler.set_snapshot_deleter([&](const DeleteSnapshot& action) -> Result<void> {
        calls.push_back(action.path);
        return {};
    });

    ASSERT_TRUE(handler.handle(Action{DeleteSnapshot{.path = "/tmp/snapshot.txt"}}).has_value());
    const auto request = *handler.effects().confirmation_request;
    EXPECT_EQ(request.id, "confirm.delete_snapshot");
    (void)handler.take_effects();

    const auto accepted = handler.handle(Action{ConfirmAccepted{.popup_id = request.id}});

    ASSERT_TRUE(accepted.has_value()) << accepted.error().display();
    ASSERT_EQ(calls.size(), 1U);
    EXPECT_EQ(calls[0], std::filesystem::path{"/tmp/snapshot.txt"});
    EXPECT_TRUE(handler.effects().refresh_requested);
}

TEST(ActionHandlerTest, SnapshotServiceErrorPostsNotification) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .now_ms = 2900,
                          }};
    handler.set_snapshot_deleter([](const DeleteSnapshot&) -> Result<void> {
        return std::unexpected(Error{ErrorKind::kIo, "delete failed"});
    });
    ASSERT_TRUE(handler.handle(Action{DeleteSnapshot{.path = "/tmp/snapshot.txt"}}).has_value());
    const auto request = *handler.effects().confirmation_request;
    (void)handler.take_effects();

    const auto accepted = handler.handle(Action{ConfirmAccepted{.popup_id = request.id}});

    ASSERT_FALSE(accepted.has_value());
    EXPECT_EQ(accepted.error().kind(), ErrorKind::kIo);
    ASSERT_EQ(handler.effects().notifications.size(), 1U);
    EXPECT_EQ(handler.effects().notifications[0].severity, ui::NotificationSeverity::kError);
    EXPECT_NE(handler.effects().notifications[0].text.find("delete failed"), std::string::npos);
}

TEST(ActionHandlerTest, NestedAttachChecksExistenceAfterConfirmation) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .safety_context = {.tmux_ancestor_count = 2, .current_pane = {}},
                          }};
    ASSERT_TRUE(handler.handle(AttachSession{.session = session()}).has_value());
    auto effects = handler.take_effects();
    ASSERT_TRUE(effects.confirmation_request.has_value());
    EXPECT_FALSE(effects.exit_request.has_value());
    EXPECT_TRUE(fake.status_calls.empty());
    ASSERT_TRUE(
        handler.handle(ConfirmAccepted{.popup_id = effects.confirmation_request->id}).has_value());
    EXPECT_TRUE(handler.effects().exit_request.has_value());
    EXPECT_EQ(fake.status_calls.size(), 1U);
}

TEST(ActionHandlerTest, OrdinaryTmuxSwitchDoesNotPrompt) {
    AppState state;
    FakeRunner fake;
    ActionHandler handler{state,
                          ActionHandlerDependencies{
                              .tmux_runner = fake.command_runner(),
                              .run_config = {},
                              .safety_context = {.tmux_ancestor_count = 1, .current_pane = {}},
                          }};
    ASSERT_TRUE(handler.handle(SwitchSession{.target = pane()}).has_value());
    EXPECT_TRUE(handler.effects().exit_request.has_value());
    EXPECT_FALSE(handler.effects().confirmation_request.has_value());
}

}  // namespace
}  // namespace lazytmux::actions
