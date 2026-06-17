#include <lazytmux/panels/panes.hpp>

#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <span>
#include <string>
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

tmux::Window window(std::string id = "@1") {
    return tmux::Window{
        .session = tmux::SessionName::from_validated("dev"),
        .index = 0,
        .id = tmux::WindowId::from_validated(std::move(id)),
        .name = "editor",
        .active = true,
        .panes = 2,
    };
}

tmux::Pane pane(std::string id, std::string command, std::string path, bool active = false) {
    return tmux::Pane{
        .window_id = tmux::WindowId::from_validated("@1"),
        .index = id == "%1" ? 0U : 1U,
        .id = tmux::PaneId::from_validated(std::move(id)),
        .command = std::move(command),
        .current_path = std::move(path),
        .active = active,
    };
}

std::string render_to_string(ftxui::Element element, int width = 100, int height = 30) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, std::move(element));
    return screen.ToString();
}

TEST(PanesPanelTest, NoSelectedWindowRefreshesToEmptyState) {
    AppState state;
    state.replace_panes({pane("%1", "nvim", "/repo")});
    PanesPanel panel{state};

    auto result = panel.refresh();

    ASSERT_TRUE(result.has_value()) << result.error().display();
    EXPECT_TRUE(state.panes().empty());
    const auto rendered = render_to_string(panel.render(false));
    EXPECT_NE(rendered.find("No selected window"), std::string::npos);
}

TEST(PanesPanelTest, RefreshCallsCommandHelperWithSelectedWindow) {
    AppState state;
    state.replace_windows({window("@1")});
    FakeRunner fake;
    fake.output = "@1|||0|||%1|||nvim|||/repo|||1\n";
    PanesPanel panel{state, fake.command_runner()};

    auto result = panel.refresh();

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_EQ(state.panes().size(), 1U);
    EXPECT_EQ(state.panes()[0].id.as_str(), "%1");
    ASSERT_EQ(fake.calls.size(), 1U);
    EXPECT_EQ(fake.calls[0][0], "list-panes");
    EXPECT_EQ(fake.calls[0][2], "@1");
}

TEST(PanesPanelTest, RefreshFailurePreservesOldDataAndStoresError) {
    AppState state;
    state.replace_windows({window("@1")});
    state.replace_panes({pane("%1", "nvim", "/repo")});
    FakeRunner fake;
    fake.output = std::unexpected(Error{ErrorKind::kExternalCommandFailure, "panes failed"});
    PanesPanel panel{state, fake.command_runner()};

    auto result = panel.refresh();

    EXPECT_FALSE(result.has_value());
    ASSERT_EQ(state.panes().size(), 1U);
    EXPECT_EQ(state.panes()[0].command, "nvim");
    ASSERT_NE(state.refresh_error(PanelKind::kPanes), nullptr);
}

TEST(PanesPanelTest, NavigationUpdatesSharedSelectedPane) {
    AppState state;
    state.replace_panes({pane("%1", "nvim", "/repo"), pane("%2", "bash", "/tmp")});
    PanesPanel panel{state};

    (void)panel.handle_key(ui::Key::named(ui::KeyCode::kArrowDown));

    ASSERT_TRUE(state.selected_pane().has_value());
    EXPECT_EQ(state.selected_pane()->as_str(), "%2");
}

TEST(PanesPanelTest, RenderScrollsSelectedPaneIntoView) {
    AppState state;
    state.replace_windows({window("@1")});
    std::vector<tmux::Pane> panes;
    panes.reserve(24);
    for (int index = 0; index < 24; ++index) {
        panes.push_back(pane("%" + std::to_string(index + 1),
                             "cmd" + std::to_string(index),
                             "/path" + std::to_string(index)));
    }
    state.replace_panes(std::move(panes));
    PanesPanel panel{state};

    for (int index = 0; index < 15; ++index) {
        (void)panel.handle_key(ui::Key::named(ui::KeyCode::kArrowDown));
    }
    const auto rendered = render_to_string(panel.render_body(true), 80, 6);

    EXPECT_NE(rendered.find("cmd15"), std::string::npos);
}

TEST(PanesPanelTest, CommandPathAndActiveMarkerRender) {
    AppState state;
    state.replace_windows({window("@1")});
    state.replace_panes({pane("%1", "nvim", "/home/pratik/repo", true)});
    PanesPanel panel{state};

    const auto rendered = render_to_string(panel.render(true));

    EXPECT_NE(rendered.find("nvim"), std::string::npos);
    EXPECT_NE(rendered.find("/home/pratik/repo"), std::string::npos);
    EXPECT_NE(rendered.find("*"), std::string::npos);
}

TEST(PanesPanelTest, FilterMatchesCommandOrPath) {
    AppState state;
    state.replace_windows({window("@1")});
    state.replace_panes({pane("%1", "nvim", "/repo"), pane("%2", "bash", "/tmp")});
    state.filter(PanelKind::kPanes).enter();
    ASSERT_TRUE(state.filter(PanelKind::kPanes).handle_key(KeyEvent{.ch = 't'}));
    PanesPanel panel{state};

    const auto rendered = render_to_string(panel.render(true));

    EXPECT_EQ(rendered.find("nvim"), std::string::npos);
    EXPECT_NE(rendered.find("bash"), std::string::npos);
}

}  // namespace
}  // namespace lazytmux::panels
