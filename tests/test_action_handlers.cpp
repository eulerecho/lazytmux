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

}  // namespace
}  // namespace lazytmux::actions
