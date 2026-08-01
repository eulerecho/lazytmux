#include <lazytmux/views/main.hpp>

#include <deque>
#include <filesystem>
#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace lazytmux::views {
namespace {

struct FakeRunner {
    std::deque<Result<std::string>> outputs;
    std::vector<std::vector<std::string>> calls;

    [[nodiscard]] tmux::CommandRunner command_runner() {
        return tmux::CommandRunner{
            .run = [this](std::span<const std::string> args,
                          const tmux::RunConfig&) -> Result<std::string> {
                calls.push_back(std::vector<std::string>{args.begin(), args.end()});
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

tmux::Pane pane(std::string id, std::string window_id = "@1") {
    return tmux::Pane{
        .window_id = tmux::WindowId::from_validated(std::move(window_id)),
        .index = id == "%1" ? 0U : 1U,
        .id = tmux::PaneId::from_validated(std::move(id)),
        .command = "nvim",
        .current_path = "/repo",
        .active = true,
    };
}

tmux::Session session(std::string name = "dev") {
    return tmux::Session{
        .id = tmux::SessionId::from_validated("$1"),
        .name = tmux::SessionName::from_validated(std::move(name)),
        .windows = 1,
        .attached = true,
        .last_activity_unix = 100,
    };
}

tmux::Window window(std::string id = "@1") {
    return tmux::Window{
        .session = tmux::SessionName::from_validated("dev"),
        .index = 0,
        .id = tmux::WindowId::from_validated(std::move(id)),
        .name = "editor",
        .active = true,
        .panes = 1,
    };
}

snapshots::Snapshot snapshot(std::filesystem::path path) {
    return snapshots::Snapshot{
        .path = std::move(path),
        .timestamp =
            snapshots::Timestamp{
                .year = 2026,
                .month = 5,
                .day = 3,
                .hour = 15,
                .minute = 0,
                .second = 0,
            },
        .session_count = 1,
        .window_count = 1,
        .session_names = {"dev"},
        .windows = {{"dev", "editor"}},
    };
}

std::string render_to_string(ftxui::Element element, int width = 100, int height = 30) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, std::move(element));
    return screen.ToString();
}

TEST(MainViewTest, NoSelectedPaneShowsEmptyState) {
    AppState state;
    MainView view{state};

    const auto rendered = render_to_string(view.render(false));

    EXPECT_NE(rendered.find("No sessions available"), std::string::npos);
    EXPECT_NE(rendered.find("then n to create"), std::string::npos);
}

TEST(MainViewTest, CacheHitAvoidsSecondCapture) {
    AppState state;
    state.replace_panes({pane("%1")});
    FakeRunner fake;
    fake.outputs.push_back(std::string{"first\n"});
    MainView view{state, fake.command_runner()};

    ASSERT_TRUE(view.refresh().has_value());
    ASSERT_TRUE(view.refresh().has_value());

    EXPECT_EQ(view.capture_count(), 1U);
    EXPECT_EQ(fake.calls.size(), 1U);
}

TEST(MainViewTest, CacheInvalidatesWhenSelectedPaneChanges) {
    AppState state;
    state.replace_panes({pane("%1"), pane("%2")});
    FakeRunner fake;
    fake.outputs.push_back(std::string{"one\n"});
    fake.outputs.push_back(std::string{"two\n"});
    MainView view{state, fake.command_runner()};

    ASSERT_TRUE(view.refresh().has_value());
    ASSERT_TRUE(state.select_pane(tmux::PaneId::from_validated("%2")));
    ASSERT_TRUE(view.refresh().has_value());

    EXPECT_EQ(view.capture_count(), 2U);
    const auto rendered = render_to_string(view.render(true));
    EXPECT_NE(rendered.find("two"), std::string::npos);
}

TEST(MainViewTest, CacheInvalidatesWhenRefreshTokenChanges) {
    AppState state;
    state.replace_panes({pane("%1")});
    FakeRunner fake;
    fake.outputs.push_back(std::string{"one\n"});
    fake.outputs.push_back(std::string{"two\n"});
    MainView view{state, fake.command_runner()};

    ASSERT_TRUE(view.refresh().has_value());
    state.bump_capture_refresh_token();
    ASSERT_TRUE(view.refresh().has_value());

    EXPECT_EQ(view.capture_count(), 2U);
}

TEST(MainViewTest, CurrentPaneDoesNotCaptureItself) {
    AppState state;
    state.replace_panes({pane("%1")});
    FakeRunner fake;
    MainView view{state,
                  fake.command_runner(),
                  {},
                  MainViewConfig{
                      .current_pane = tmux::PaneId::from_validated("%1"),
                  }};

    ASSERT_TRUE(view.refresh().has_value());

    EXPECT_TRUE(fake.calls.empty());
    EXPECT_EQ(view.capture_count(), 0U);
    const auto rendered = render_to_string(view.render(true));
    EXPECT_NE(rendered.find("Current lazytmux pane"), std::string::npos);
}

TEST(MainViewTest, SessionContextRendersOverview) {
    AppState state;
    state.replace_sessions({session()});
    state.replace_windows({window()});
    state.replace_panes({pane("%1")});
    MainView view{state};

    const auto rendered = render_to_string(view.render(true,
                                                       MainViewContext{
                                                           .source = PanelKind::kSessions,
                                                           .snapshot_path = std::nullopt,
                                                           .snapshot_date = std::nullopt,
                                                       }));

    EXPECT_NE(rendered.find("Session Overview"), std::string::npos);
    EXPECT_NE(rendered.find("dev"), std::string::npos);
    EXPECT_NE(rendered.find("0:editor"), std::string::npos);
    EXPECT_NE(rendered.find("nvim"), std::string::npos);
}

TEST(MainViewTest, SnapshotContextRendersSnapshotTree) {
    AppState state;
    const auto path = std::filesystem::path{"/tmp/tmux_resurrect_20260503T150000.txt"};
    state.replace_snapshots({snapshot(path)});
    MainView view{state};

    const auto rendered = render_to_string(view.render(true,
                                                       MainViewContext{
                                                           .source = PanelKind::kSnapshots,
                                                           .snapshot_path = path,
                                                           .snapshot_date = "2026-05-03",
                                                       }));

    EXPECT_NE(rendered.find("Snapshot Overview"), std::string::npos);
    EXPECT_NE(rendered.find("tmux_resurrect_20260503T150000.txt"), std::string::npos);
    EXPECT_NE(rendered.find("editor"), std::string::npos);
}

TEST(MainViewTest, CapturedRowsStayInsideViewport) {
    AppState state;
    state.replace_panes({pane("%1")});
    FakeRunner fake;
    fake.outputs.push_back(std::string{"\x1b[48;2;74;34;29m"} + std::string(80, 'x') + "\x1b[0m\n");
    MainView view{state, fake.command_runner()};

    ASSERT_TRUE(view.refresh().has_value());

    auto rendered =
        render_to_string(ftxui::hbox({
                             view.render_body() | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 12),
                             ftxui::text("MARK"),
                         }),
                         24,
                         4);

    EXPECT_NE(rendered.find("MARK"), std::string::npos);
}

TEST(MainViewTest, CaptureErrorPreservesPreviousContent) {
    AppState state;
    state.replace_panes({pane("%1")});
    FakeRunner fake;
    fake.outputs.push_back(std::string{"previous\n"});
    fake.outputs.push_back(
        std::unexpected(Error{ErrorKind::kExternalCommandFailure, "capture failed"}));
    MainView view{state, fake.command_runner()};

    ASSERT_TRUE(view.refresh().has_value());
    state.bump_capture_refresh_token();
    auto result = view.refresh();

    EXPECT_FALSE(result.has_value());
    const auto rendered = render_to_string(view.render(true));
    EXPECT_NE(rendered.find("previous"), std::string::npos);
    ASSERT_NE(state.refresh_error(PanelKind::kMain), nullptr);
}

TEST(MainViewTest, LargeCapturedOutputReportsBoundedOutputError) {
    AppState state;
    state.replace_panes({pane("%1")});
    FakeRunner fake;
    fake.outputs.push_back(std::string(20, 'x'));
    MainView view{state,
                  fake.command_runner(),
                  {},
                  MainViewConfig{.max_capture_bytes = 8, .current_pane = {}}};

    auto result = view.refresh();

    EXPECT_FALSE(result.has_value());
    const auto* error = state.refresh_error(PanelKind::kMain);
    ASSERT_NE(error, nullptr);
    EXPECT_NE(error->message().find("exceeded view limit"), std::string::npos);
}

}  // namespace
}  // namespace lazytmux::views
