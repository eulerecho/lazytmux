#include <lazytmux/app_state.hpp>
#include <lazytmux/panels/panes.hpp>
#include <lazytmux/panels/sessions.hpp>
#include <lazytmux/panels/snapshots.hpp>
#include <lazytmux/panels/status.hpp>
#include <lazytmux/panels/windows.hpp>
#include <lazytmux/ui/app.hpp>
#include <lazytmux/ui/panel.hpp>
#include <lazytmux/views/main.hpp>

#include <ftxui/component/component.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/screen/terminal.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

std::int64_t now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

lazytmux::tmux::Session session(std::string id,
                                std::string name,
                                std::uint32_t windows,
                                bool attached) {
    return lazytmux::tmux::Session{
        .id = lazytmux::tmux::SessionId::from_validated(std::move(id)),
        .name = lazytmux::tmux::SessionName::from_validated(std::move(name)),
        .windows = windows,
        .attached = attached,
        .last_activity_unix = 1776464199,
    };
}

lazytmux::tmux::Window window(std::string id,
                              std::uint32_t index,
                              std::string name,
                              bool active) {
    return lazytmux::tmux::Window{
        .session = lazytmux::tmux::SessionName::from_validated("dev"),
        .index = index,
        .id = lazytmux::tmux::WindowId::from_validated(std::move(id)),
        .name = std::move(name),
        .active = active,
        .panes = 2,
    };
}

lazytmux::tmux::Pane pane(std::string id,
                          std::uint32_t index,
                          std::string command,
                          std::string path,
                          bool active) {
    return lazytmux::tmux::Pane{
        .window_id = lazytmux::tmux::WindowId::from_validated("@1"),
        .index = index,
        .id = lazytmux::tmux::PaneId::from_validated(std::move(id)),
        .command = std::move(command),
        .current_path = std::move(path),
        .active = active,
    };
}

lazytmux::snapshots::Snapshot snapshot(std::filesystem::path path,
                                       lazytmux::snapshots::Timestamp timestamp,
                                       std::vector<std::string> sessions) {
    return lazytmux::snapshots::Snapshot{
        .path = std::move(path),
        .timestamp = timestamp,
        .session_count = static_cast<std::uint32_t>(sessions.size()),
        .window_count = 2,
        .session_names = std::move(sessions),
        .windows = {{"dev", "editor"}, {"dev", "shell"}},
    };
}

lazytmux::tmux::CommandRunner capture_runner() {
    return lazytmux::tmux::CommandRunner{
        .run =
            [](std::span<const std::string>, const lazytmux::tmux::RunConfig&)
            -> lazytmux::Result<std::string> {
            return "\x1b[1;32mready\x1b[0m lazytmux panels demo\n"
                   "$ git status --short\n"
                   "## ee.feat-panels-main-views\n";
        },
        .run_status =
            [](std::span<const std::string>, const lazytmux::tmux::RunConfig&)
            -> lazytmux::Result<bool> { return true; },
    };
}

void load_fake_state(lazytmux::AppState& state) {
    state.set_server_info(lazytmux::tmux::ServerInfo{
        .server_pid = 12899,
        .session_count = 3,
        .start_time_unix = 1776464199,
    });
    state.replace_clients({
        lazytmux::tmux::Client{
            .pid = 46640,
            .session = lazytmux::tmux::SessionName::from_validated("dev"),
            .tty = lazytmux::tmux::ClientTty::from_validated("/dev/pts/2"),
            .term = "xterm-256color",
        },
    });
    state.replace_sessions({
        session("$1", "dev", 3, true),
        session("$2", "ops", 2, false),
        session("$3", "notes", 4, false),
    });
    state.replace_windows({
        window("@1", 0, "editor", true),
        window("@2", 1, "logs", false),
        window("@3", 2, "shell", false),
    });
    state.replace_panes({
        pane("%1", 0, "nvim", "/home/pratik/workspace/lazytmux", true),
        pane("%2", 1, "bash", "/home/pratik", false),
    });
    state.replace_snapshots({
        snapshot("/tmp/tmux_resurrect_20260503T150000.txt",
                 lazytmux::snapshots::Timestamp{.year = 2026,
                                                .month = 5,
                                                .day = 3,
                                                .hour = 15,
                                                .minute = 0,
                                                .second = 0},
                 {"dev", "ops"}),
        snapshot("/tmp/tmux_resurrect_20260502T210000.txt",
                 lazytmux::snapshots::Timestamp{.year = 2026,
                                                .month = 5,
                                                .day = 2,
                                                .hour = 21,
                                                .minute = 0,
                                                .second = 0},
                 {"notes"}),
    });
}

template <typename Panel>
lazytmux::ui::PanelSpec panel_spec(std::string id, Panel& panel) {
    return lazytmux::ui::PanelSpec{
        .id = lazytmux::ui::PanelId{std::move(id)},
        .render = [&panel](bool focused) { return panel.render(focused); },
        .handle_key = [&panel](const lazytmux::ui::Key& key) { return panel.handle_key(key); },
    };
}

lazytmux::ui::PanelSpec status_summary_spec() {
    return lazytmux::ui::PanelSpec{
        .id = lazytmux::ui::PanelId{"status"},
        .render =
            [](bool focused) {
                return ftxui::vbox({
                    lazytmux::ui::render_panel_title("[1]-Status", focused),
                    ftxui::text("lazytmux -> ee.feat-panels-main-views"),
                });
            },
        .handle_key = [](const lazytmux::ui::Key&) -> std::optional<lazytmux::ui::Action> {
            return std::nullopt;
        },
    };
}

lazytmux::ui::PanelSpec main_spec(lazytmux::views::MainView& view) {
    return lazytmux::ui::PanelSpec{
        .id = lazytmux::ui::PanelId{"main"},
        .render = [&view](bool focused) { return view.render(focused); },
        .handle_key = [](const lazytmux::ui::Key&) -> std::optional<lazytmux::ui::Action> {
            return std::nullopt;
        },
    };
}

lazytmux::ui::PanelLayoutRenderer lazygit_layout() {
    namespace ui = lazytmux::ui;
    return [](std::vector<ui::RenderedPanel> panels) {
        auto take = [&](std::string_view id) {
            const auto it = std::ranges::find_if(panels, [&](const ui::RenderedPanel& panel) {
                return panel.id.as_str() == id;
            });
            if (it == panels.end()) {
                return ftxui::text("");
            }
            auto element = std::move(it->element);
            if (it->focused) {
                return std::move(element) | ftxui::borderDouble;
            }
            return std::move(element) | ftxui::border;
        };

        auto command_log = ftxui::vbox({
                               ftxui::text("Command log"),
                               ftxui::text("  tmux capture-pane -p -t %1 -S -"),
                           }) |
                           ftxui::border | ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, 4);

        auto keybar = ftxui::hbox({
            ftxui::text("Focus: tab"),
            ftxui::text(" | "),
            ftxui::text("Filter: f"),
            ftxui::text(" | "),
            ftxui::text("Select: up/down"),
            ftxui::text(" | "),
            ftxui::text("Quit: q"),
            ftxui::text(" | "),
            ftxui::text("Keybindings: ?"),
        }) | ftxui::color(ftxui::Color::Cyan);

        auto sidebar = ftxui::vbox({
                           take("status") | ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, 4),
                           take("sessions") | ftxui::flex,
                           take("windows") | ftxui::flex,
                           take("panes") | ftxui::flex,
                           take("snapshots") | ftxui::flex,
                       }) |
                       ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 54);

        auto detail = ftxui::vbox({
            take("main") | ftxui::flex,
            std::move(command_log),
            std::move(keybar),
        });

        return ftxui::hbox({std::move(sidebar), std::move(detail) | ftxui::flex});
    };
}

}  // namespace

int main() {
    namespace panels = lazytmux::panels;
    namespace ui = lazytmux::ui;
    namespace views = lazytmux::views;

    lazytmux::AppState state;
    load_fake_state(state);

    panels::SessionsPanel sessions{state};
    panels::WindowsPanel windows{state};
    panels::PanesPanel panes{state};
    panels::SnapshotsPanel snapshots{state};
    views::MainView main_view{state, capture_runner()};
    (void)main_view.refresh();

    ui::App app;
    app.register_panel(status_summary_spec());
    app.register_panel(panel_spec("sessions", sessions));
    app.register_panel(panel_spec("windows", windows));
    app.register_panel(panel_spec("panes", panes));
    app.register_panel(panel_spec("snapshots", snapshots));
    app.register_panel(main_spec(main_view));
    app.set_panel_layout(lazygit_layout());

    (void)app.keymap().bind(ui::KeyScope::global(), ui::KeyChord::single(ui::Key::character('q')),
                            ui::Quit{});
    (void)app.keymap().bind(ui::KeyScope::global(),
                            ui::KeyChord::single(ui::Key::named(ui::KeyCode::kTab)),
                            ui::FocusNext{});
    (void)app.keymap().bind(ui::KeyScope::global(),
                            ui::KeyChord::single(ui::Key::named(ui::KeyCode::kTab, true)),
                            ui::FocusPrevious{});

    auto screen = ftxui::ScreenInteractive::Fullscreen();
    auto component = ftxui::Renderer([&] {
        const auto size = ftxui::Terminal::Size();
        app.tick(now_ms());
        return app.render(size.dimx, size.dimy);
    });
    component = ftxui::CatchEvent(component, [&](const ftxui::Event& event) {
        const bool handled = app.handle_event(event, now_ms());
        if (app.quit_requested()) {
            screen.ExitLoopClosure()();
        }
        return handled;
    });

    screen.Loop(component);
    return 0;
}
