#include <lazytmux/panels/status.hpp>

#include <deque>
#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lazytmux::panels {
namespace {

struct RecordedCall {
    std::vector<std::string> args;
};

struct FakeRunner {
    std::deque<Result<std::string>> outputs;
    std::vector<RecordedCall> calls;

    [[nodiscard]] tmux::CommandRunner command_runner() {
        return tmux::CommandRunner{
            .run = [this](std::span<const std::string> args,
                          const tmux::RunConfig&) -> Result<std::string> {
                calls.push_back(
                    RecordedCall{.args = std::vector<std::string>{args.begin(), args.end()}});
                auto result = std::move(outputs.front());
                outputs.pop_front();
                return result;
            },
            .run_status = [](std::span<const std::string>, const tmux::RunConfig&) -> Result<bool> {
                return true;
            },
        };
    }
};

std::string render_to_string(ftxui::Element element, int width = 100, int height = 30) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, std::move(element));
    return screen.ToString();
}

TEST(StatusPanelTest, RefreshSuccessPopulatesServerAndClients) {
    AppState state;
    FakeRunner fake;
    fake.outputs.push_back(std::string{"12899|||4|||1776464199\n"});
    fake.outputs.push_back(std::string{"46640|||dev|||/dev/pts/2|||xterm-256color\n"});
    StatusPanel panel{state, fake.command_runner()};

    auto result = panel.refresh();

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_TRUE(state.server_info().has_value());
    EXPECT_EQ(state.server_info()->server_pid, 12899U);
    ASSERT_EQ(state.clients().size(), 1U);
    EXPECT_EQ(state.clients()[0].term, "xterm-256color");
    EXPECT_EQ(state.refresh_error(PanelKind::kStatus), nullptr);
}

TEST(StatusPanelTest, RefreshFailurePreservesOldDataAndStoresError) {
    AppState state;
    state.set_server_info(tmux::ServerInfo{
        .server_pid = 1,
        .session_count = 1,
        .start_time_unix = 10,
    });
    FakeRunner fake;
    fake.outputs.push_back(
        std::unexpected(Error{ErrorKind::kExternalCommandFailure, "tmux failed"}));
    StatusPanel panel{state, fake.command_runner()};

    auto result = panel.refresh();

    EXPECT_FALSE(result.has_value());
    ASSERT_TRUE(state.server_info().has_value());
    EXPECT_EQ(state.server_info()->server_pid, 1U);
    const auto* error = state.refresh_error(PanelKind::kStatus);
    ASSERT_NE(error, nullptr);
    EXPECT_NE(error->message().find("tmux failed"), std::string_view::npos);
}

TEST(StatusPanelTest, TabSwitchingChangesRenderedSection) {
    AppState state;
    state.set_server_info(tmux::ServerInfo{
        .server_pid = 12899,
        .session_count = 2,
        .start_time_unix = 1776464199,
    });
    state.replace_clients({tmux::Client{
        .pid = 46640,
        .session = tmux::SessionName::from_validated("dev"),
        .tty = tmux::ClientTty::from_validated("/dev/pts/2"),
        .term = "screen-256color",
    }});
    StatusPanel panel{state};

    const auto server_rendered = render_to_string(panel.render(true));
    EXPECT_NE(server_rendered.find("server pid: 12899"), std::string::npos);

    (void)panel.handle_key(ui::Key::named(ui::KeyCode::kArrowRight));
    const auto clients_rendered = render_to_string(panel.render(true));
    EXPECT_NE(clients_rendered.find("screen-256color"), std::string::npos);
    EXPECT_EQ(clients_rendered.find("server pid: 12899"), std::string::npos);
}

TEST(StatusPanelTest, RenderSmokeHandlesEmptyStateAtMinimumSize) {
    AppState state;
    StatusPanel panel{state};

    const auto rendered = render_to_string(panel.render(false));

    EXPECT_NE(rendered.find("Status"), std::string::npos);
    EXPECT_NE(rendered.find("No server info"), std::string::npos);
}

}  // namespace
}  // namespace lazytmux::panels
