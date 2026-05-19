#include <lazytmux/app_state.hpp>
#include <lazytmux/panels/panes.hpp>
#include <lazytmux/panels/sessions.hpp>
#include <lazytmux/panels/snapshots.hpp>
#include <lazytmux/panels/status.hpp>
#include <lazytmux/panels/windows.hpp>
#include <lazytmux/ui/app.hpp>
#include <lazytmux/views/main.hpp>

#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace lazytmux {
namespace {

tmux::Session session(std::string id, std::string name) {
    return tmux::Session{
        .id = tmux::SessionId::from_validated(std::move(id)),
        .name = tmux::SessionName::from_validated(std::move(name)),
        .windows = 2,
        .attached = false,
        .last_activity_unix = 100,
    };
}

tmux::Window window(std::string id, std::string name) {
    return tmux::Window{
        .session = tmux::SessionName::from_validated("dev"),
        .index = id == "@1" ? 0U : 1U,
        .id = tmux::WindowId::from_validated(std::move(id)),
        .name = std::move(name),
        .active = id == "@1",
        .panes = 2,
    };
}

tmux::Pane pane(std::string id, std::string command) {
    return tmux::Pane{
        .window_id = tmux::WindowId::from_validated("@1"),
        .index = id == "%1" ? 0U : 1U,
        .id = tmux::PaneId::from_validated(std::move(id)),
        .command = std::move(command),
        .current_path = "/repo",
        .active = id == "%1",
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

tmux::CommandRunner capture_runner() {
    return tmux::CommandRunner{
        .run =
            [](std::span<const std::string>, const tmux::RunConfig&) -> Result<std::string> {
            return "\x1b[32mready\x1b[0m\n";
        },
        .run_status = [](std::span<const std::string>, const tmux::RunConfig&) -> Result<bool> {
            return true;
        },
    };
}

void load_state(AppState& state) {
    state.set_server_info(tmux::ServerInfo{
        .server_pid = 12899,
        .session_count = 2,
        .start_time_unix = 1776464199,
    });
    state.replace_clients({tmux::Client{
        .pid = 46640,
        .session = tmux::SessionName::from_validated("dev"),
        .tty = tmux::ClientTty::from_validated("/dev/pts/2"),
        .term = "xterm-256color",
    }});
    state.replace_sessions({session("$1", "dev"), session("$2", "ops")});
    state.replace_windows({window("@1", "editor"), window("@2", "logs")});
    state.replace_panes({pane("%1", "nvim"), pane("%2", "bash")});
    state.replace_snapshots({snapshot("/tmp/tmux_resurrect_20260503T150000.txt")});
}

template <typename Panel>
ui::PanelSpec panel_spec(std::string id, Panel& panel) {
    return ui::PanelSpec{
        .id = ui::PanelId{std::move(id)},
        .render = [&panel](bool focused) { return panel.render(focused); },
        .handle_key = [&panel](const ui::Key& key) { return panel.handle_key(key); },
    };
}

ui::PanelSpec main_spec(views::MainView& view) {
    return ui::PanelSpec{
        .id = ui::PanelId{"main"},
        .render = [&view](bool focused) { return view.render(focused); },
        .handle_key = [](const ui::Key&) -> std::optional<ui::Action> { return std::nullopt; },
    };
}

std::string render_to_string(const ui::App& app, int width = 100, int height = 30) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, app.render(width, height));
    return screen.ToString();
}

struct CompositionFixture {
    AppState state;
    panels::StatusPanel status;
    panels::SessionsPanel sessions;
    panels::WindowsPanel windows;
    panels::PanesPanel panes;
    panels::SnapshotsPanel snapshots;
    views::MainView main_view;
    ui::App app;

    CompositionFixture()
        : status(state),
          sessions(state),
          windows(state),
          panes(state),
          snapshots(state),
          main_view(state, capture_runner()) {
        load_state(state);
        (void)main_view.refresh();
        app.register_panel(panel_spec("status", status));
        app.register_panel(panel_spec("sessions", sessions));
        app.register_panel(panel_spec("windows", windows));
        app.register_panel(panel_spec("panes", panes));
        app.register_panel(panel_spec("snapshots", snapshots));
        app.register_panel(main_spec(main_view));
        (void)app.keymap().bind(ui::KeyScope::global(),
                                ui::KeyChord::single(ui::Key::named(ui::KeyCode::kTab)),
                                ui::FocusNext{});
    }
};

TEST(PanelCompositionTest, RendersAllPanelsAtMinimumSize) {
    CompositionFixture fixture;

    const auto rendered = render_to_string(fixture.app);

    EXPECT_NE(rendered.find("Status"), std::string::npos);
    EXPECT_NE(rendered.find("Sessions"), std::string::npos);
    EXPECT_NE(rendered.find("Windows"), std::string::npos);
    EXPECT_NE(rendered.find("Panes"), std::string::npos);
    EXPECT_NE(rendered.find("Snapshots"), std::string::npos);
    EXPECT_NE(rendered.find("ready"), std::string::npos);
}

TEST(PanelCompositionTest, TooSmallTerminalUsesAppTooSmallState) {
    CompositionFixture fixture;

    const auto rendered = render_to_string(fixture.app, 80, 24);

    EXPECT_NE(rendered.find("Terminal too small"), std::string::npos);
}

TEST(PanelCompositionTest, FocusCyclingMovesThroughRegisteredPanels) {
    CompositionFixture fixture;

    ASSERT_TRUE(fixture.app.focus().current().has_value());
    EXPECT_EQ(fixture.app.focus().current()->as_str(), "status");

    EXPECT_TRUE(fixture.app.handle_key(ui::Key::named(ui::KeyCode::kTab), 100));

    ASSERT_TRUE(fixture.app.focus().current().has_value());
    EXPECT_EQ(fixture.app.focus().current()->as_str(), "sessions");
}

TEST(PanelCompositionTest, FocusedListPanelAcceptsFilterTyping) {
    CompositionFixture fixture;
    ASSERT_TRUE(fixture.app.focus().focus(ui::PanelId{"sessions"}));

    (void)fixture.app.handle_key(ui::Key::character('f'), 100);
    (void)fixture.app.handle_key(ui::Key::character('o'), 110);

    EXPECT_EQ(fixture.state.filter(PanelKind::kSessions).buffer(), "o");
}

}  // namespace
}  // namespace lazytmux
