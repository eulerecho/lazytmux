#include <lazytmux/panels/windows.hpp>

#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lazytmux::panels {
namespace {

struct FakeRunner {
    Result<std::string> output{std::string{}};
    std::vector<std::vector<std::string>> calls;

    [[nodiscard]] tmux::CommandRunner command_runner() {
        return tmux::CommandRunner{
            .run = [this](std::span<const std::string> args,
                          const tmux::RunConfig&) -> Result<std::string> {
                calls.push_back(std::vector<std::string>{args.begin(), args.end()});
                return output;
            },
            .run_status = [](std::span<const std::string>, const tmux::RunConfig&) -> Result<bool> {
                return true;
            },
        };
    }
};

tmux::Session session(std::string name = "dev") {
    return tmux::Session{
        .id = tmux::SessionId::from_validated("$1"),
        .name = tmux::SessionName::from_validated(std::move(name)),
        .windows = 2,
        .attached = false,
        .last_activity_unix = 100,
    };
}

tmux::Window window(std::string id, std::string name, bool active = false) {
    return tmux::Window{
        .session = tmux::SessionName::from_validated("dev"),
        .index = id == "@1" ? 0U : 1U,
        .id = tmux::WindowId::from_validated(std::move(id)),
        .name = std::move(name),
        .active = active,
        .panes = 2,
    };
}

std::string render_to_string(ftxui::Element element, int width = 100, int height = 30) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, std::move(element));
    return screen.ToString();
}

TEST(WindowsPanelTest, NoSelectedSessionRefreshesToEmptyState) {
    AppState state;
    state.replace_windows({window("@1", "editor")});
    WindowsPanel panel{state};

    auto result = panel.refresh();

    ASSERT_TRUE(result.has_value()) << result.error().display();
    EXPECT_TRUE(state.windows().empty());
    const auto rendered = render_to_string(panel.render(false));
    EXPECT_NE(rendered.find("No selected session"), std::string::npos);
}

TEST(WindowsPanelTest, RefreshCallsCommandHelperWithSelectedSession) {
    AppState state;
    state.replace_sessions({session("dev")});
    FakeRunner fake;
    fake.output = "dev|||0|||@1|||editor|||1|||2\n";
    WindowsPanel panel{state, fake.command_runner()};

    auto result = panel.refresh();

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_EQ(state.windows().size(), 1U);
    EXPECT_EQ(state.windows()[0].id.as_str(), "@1");
    ASSERT_EQ(fake.calls.size(), 1U);
    EXPECT_EQ(fake.calls[0][0], "list-windows");
    EXPECT_EQ(fake.calls[0][2], "dev");
}

TEST(WindowsPanelTest, RefreshFailurePreservesOldDataAndStoresError) {
    AppState state;
    state.replace_sessions({session("dev")});
    state.replace_windows({window("@1", "editor")});
    FakeRunner fake;
    fake.output = std::unexpected(Error{ErrorKind::kExternalCommandFailure, "windows failed"});
    WindowsPanel panel{state, fake.command_runner()};

    auto result = panel.refresh();

    EXPECT_FALSE(result.has_value());
    ASSERT_EQ(state.windows().size(), 1U);
    EXPECT_EQ(state.windows()[0].name, "editor");
    ASSERT_NE(state.refresh_error(PanelKind::kWindows), nullptr);
}

TEST(WindowsPanelTest, NavigationUpdatesSharedSelectedWindow) {
    AppState state;
    state.replace_windows({window("@1", "editor"), window("@2", "logs")});
    WindowsPanel panel{state};

    (void)panel.handle_key(ui::Key::named(ui::KeyCode::kArrowDown));

    ASSERT_TRUE(state.selected_window().has_value());
    EXPECT_EQ(state.selected_window()->as_str(), "@2");
}

TEST(WindowsPanelTest, RenderScrollsSelectedWindowIntoView) {
    AppState state;
    state.replace_sessions({session("dev")});
    std::vector<tmux::Window> windows;
    windows.reserve(24);
    for (int index = 0; index < 24; ++index) {
        windows.push_back(
            window("@" + std::to_string(index + 1), "window" + std::to_string(index)));
    }
    state.replace_windows(std::move(windows));
    WindowsPanel panel{state};

    for (int index = 0; index < 15; ++index) {
        (void)panel.handle_key(ui::Key::named(ui::KeyCode::kArrowDown));
    }
    const auto rendered = render_to_string(panel.render_body(true), 80, 6);

    EXPECT_NE(rendered.find("window15"), std::string::npos);
}

TEST(WindowsPanelTest, ActiveMarkerRenders) {
    AppState state;
    state.replace_sessions({session("dev")});
    state.replace_windows({window("@1", "editor", true)});
    WindowsPanel panel{state};

    const auto rendered = render_to_string(panel.render(true));

    EXPECT_NE(rendered.find("editor"), std::string::npos);
    EXPECT_NE(rendered.find("*"), std::string::npos);
}

TEST(WindowsPanelTest, FilterNarrowsRenderedList) {
    AppState state;
    state.replace_sessions({session("dev")});
    state.replace_windows({window("@1", "editor"), window("@2", "logs")});
    state.filter(PanelKind::kWindows).enter();
    ASSERT_TRUE(state.filter(PanelKind::kWindows).handle_key(KeyEvent{.ch = 'l'}));
    WindowsPanel panel{state};

    const auto rendered = render_to_string(panel.render(true));

    EXPECT_EQ(rendered.find("editor"), std::string::npos);
    EXPECT_NE(rendered.find("logs"), std::string::npos);
}

}  // namespace
}  // namespace lazytmux::panels
