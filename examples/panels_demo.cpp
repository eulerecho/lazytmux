#include <lazytmux/ansi.hpp>
#include <lazytmux/app_state.hpp>
#include <lazytmux/panels/panes.hpp>
#include <lazytmux/panels/sessions.hpp>
#include <lazytmux/panels/snapshots.hpp>
#include <lazytmux/panels/windows.hpp>
#include <lazytmux/snapshots/ops.hpp>
#include <lazytmux/ui/app.hpp>
#include <lazytmux/ui/panel.hpp>
#include <lazytmux/ui/popups/help.hpp>

#include <ftxui/component/component.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/screen.hpp>
#include <ftxui/screen/terminal.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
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

constexpr std::string_view kDemoCapture =
    "\x1b[1;32mready\x1b[0m lazytmux panels demo\n"
    "$ git status --short\n"
    "## ee.feat-panels-main-views\n";

class TitledBorder final : public ftxui::Node {
public:
    TitledBorder(ftxui::Element title,
                 ftxui::Element content,
                 std::optional<ftxui::Color> border_color)
        : Node(ftxui::Elements{std::move(content), std::move(title)}),
          border_color_(border_color) {}

    void ComputeRequirement() override {
        Node::ComputeRequirement();
        requirement_ = children_[0]->requirement();
        requirement_.min_x += 2;
        requirement_.min_y += 2;
        requirement_.min_x = std::max(requirement_.min_x, children_[1]->requirement().min_x + 2);
        requirement_.focused.box.x_min++;
        requirement_.focused.box.x_max++;
        requirement_.focused.box.y_min++;
        requirement_.focused.box.y_max++;
    }

    void SetBox(ftxui::Box box) override {
        Node::SetBox(box);

        auto title_box = ftxui::Box{
            .x_min = box.x_min + 1,
            .x_max = std::min(box.x_max - 1, box.x_min + children_[1]->requirement().min_x),
            .y_min = box.y_min,
            .y_max = box.y_min,
        };
        children_[1]->SetBox(title_box);

        box.x_min++;
        box.x_max--;
        box.y_min++;
        box.y_max--;
        children_[0]->SetBox(box);
    }

    void Render(ftxui::Screen& screen) override {
        children_[0]->Render(screen);
        if (box_.x_min >= box_.x_max || box_.y_min >= box_.y_max) {
            return;
        }

        screen.at(box_.x_min, box_.y_min) = "┌";
        screen.at(box_.x_max, box_.y_min) = "┐";
        screen.at(box_.x_min, box_.y_max) = "└";
        screen.at(box_.x_max, box_.y_max) = "┘";

        for (int x = box_.x_min + 1; x < box_.x_max; ++x) {
            auto& top = screen.PixelAt(x, box_.y_min);
            auto& bottom = screen.PixelAt(x, box_.y_max);
            top.character = "─";
            bottom.character = "─";
            top.automerge = true;
            bottom.automerge = true;
        }
        for (int y = box_.y_min + 1; y < box_.y_max; ++y) {
            auto& left = screen.PixelAt(box_.x_min, y);
            auto& right = screen.PixelAt(box_.x_max, y);
            left.character = "│";
            right.character = "│";
            left.automerge = true;
            right.automerge = true;
        }

        children_[1]->Render(screen);
        if (!border_color_.has_value()) {
            return;
        }
        for (int x = box_.x_min; x <= box_.x_max; ++x) {
            screen.PixelAt(x, box_.y_min).foreground_color = *border_color_;
            screen.PixelAt(x, box_.y_max).foreground_color = *border_color_;
        }
        for (int y = box_.y_min; y <= box_.y_max; ++y) {
            screen.PixelAt(box_.x_min, y).foreground_color = *border_color_;
            screen.PixelAt(box_.x_max, y).foreground_color = *border_color_;
        }
    }

private:
    std::optional<ftxui::Color> border_color_;
};

ftxui::Element titled_border(ftxui::Element title,
                             ftxui::Element content,
                             std::optional<ftxui::Color> border_color = std::nullopt) {
    return std::make_shared<TitledBorder>(std::move(title), std::move(content), border_color);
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

ftxui::Element selected_row(ftxui::Element row, bool selected, bool focused) {
    if (selected && focused) {
        return std::move(row) | ftxui::inverted;
    }
    return row;
}

bool show_filter(const lazytmux::AppState& state, lazytmux::PanelKind panel) {
    const auto& filter = state.filter(panel);
    return filter.is_active() || !filter.buffer().empty();
}

void add_filter_row(ftxui::Elements& rows,
                    const lazytmux::AppState& state,
                    lazytmux::PanelKind panel) {
    if (!show_filter(state, panel)) {
        return;
    }
    rows.push_back(ftxui::text("filter: " + std::string{state.filter(panel).buffer()}) |
                   ftxui::dim);
}

std::optional<lazytmux::ui::Action> ignored_key(const lazytmux::ui::Key&) {
    return std::nullopt;
}

template <typename Panel, typename RenderBody>
lazytmux::ui::PanelSpec body_panel_spec(std::string id, Panel& panel, RenderBody render_body) {
    return lazytmux::ui::PanelSpec{
        .id = lazytmux::ui::PanelId{std::move(id)},
        .render = [render_body = std::move(render_body)](bool focused) {
            return render_body(focused);
        },
        .handle_key = [&panel](const lazytmux::ui::Key& key) { return panel.handle_key(key); },
    };
}

template <typename Popup>
lazytmux::ui::PopupSpec popup_spec(Popup& popup) {
    return lazytmux::ui::PopupSpec{
        .id = popup.id(),
        .render = [&popup](bool focused) { return popup.render(focused); },
        .handle_key = [&popup](const lazytmux::ui::Key& key) { return popup.handle_key(key); },
    };
}

lazytmux::ui::PanelSpec status_summary_spec() {
    return lazytmux::ui::PanelSpec{
        .id = lazytmux::ui::PanelId{"status"},
        .render = [](bool) { return ftxui::text("lazytmux -> ee.feat-panels-main-views"); },
        .handle_key = ignored_key,
    };
}

ftxui::Element render_sessions_body(const lazytmux::AppState& state,
                                    const lazytmux::panels::SessionsPanel& panel,
                                    bool focused) {
    ftxui::Elements rows;
    add_filter_row(rows, state, lazytmux::PanelKind::kSessions);

    const auto visible = panel.visible_sessions();
    if (visible.empty()) {
        rows.push_back(ftxui::text(state.sessions().empty() ? "No sessions" : "No matching sessions") |
                       ftxui::center);
        return ftxui::vbox(std::move(rows));
    }

    rows.reserve(rows.size() + visible.size());
    for (const auto& row : visible) {
        const auto& session = *row.item;
        const bool selected =
            state.selected_session().has_value() && *state.selected_session() == session.name;
        rows.push_back(selected_row(
            ftxui::hbox({
                ftxui::text(selected ? ">" : " ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
                ftxui::text(session.attached ? "*" : " ") |
                    ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
                ftxui::text(std::string{session.name.as_str()}) | ftxui::flex,
                ftxui::text(std::to_string(session.windows) + "w") |
                    ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 6),
            }),
            selected,
            focused));
    }
    return ftxui::vbox(std::move(rows));
}

ftxui::Element render_windows_body(const lazytmux::AppState& state,
                                   const lazytmux::panels::WindowsPanel& panel,
                                   bool focused) {
    ftxui::Elements rows;
    add_filter_row(rows, state, lazytmux::PanelKind::kWindows);

    const auto visible = panel.visible_windows();
    if (!state.selected_session().has_value()) {
        rows.push_back(ftxui::text("No selected session") | ftxui::center);
        return ftxui::vbox(std::move(rows));
    }
    if (visible.empty()) {
        rows.push_back(ftxui::text(state.windows().empty() ? "No windows" : "No matching windows") |
                       ftxui::center);
        return ftxui::vbox(std::move(rows));
    }

    rows.reserve(rows.size() + visible.size());
    for (const auto& row : visible) {
        const auto& window = *row.item;
        const bool selected =
            state.selected_window().has_value() && *state.selected_window() == window.id;
        rows.push_back(selected_row(
            ftxui::hbox({
                ftxui::text(selected ? ">" : " ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
                ftxui::text(window.active ? "*" : " ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
                ftxui::text(std::to_string(window.index) + ":" + window.name) | ftxui::flex,
                ftxui::text(std::to_string(window.panes) + " panes") |
                    ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 10),
            }),
            selected,
            focused));
    }
    return ftxui::vbox(std::move(rows));
}

ftxui::Element render_panes_body(const lazytmux::AppState& state,
                                 const lazytmux::panels::PanesPanel& panel,
                                 bool focused) {
    ftxui::Elements rows;
    add_filter_row(rows, state, lazytmux::PanelKind::kPanes);

    const auto visible = panel.visible_panes();
    if (!state.selected_window().has_value()) {
        rows.push_back(ftxui::text("No selected window") | ftxui::center);
        return ftxui::vbox(std::move(rows));
    }
    if (visible.empty()) {
        rows.push_back(ftxui::text(state.panes().empty() ? "No panes" : "No matching panes") |
                       ftxui::center);
        return ftxui::vbox(std::move(rows));
    }

    rows.reserve(rows.size() + visible.size());
    for (const auto& row : visible) {
        const auto& pane = *row.item;
        const bool selected = state.selected_pane().has_value() && *state.selected_pane() == pane.id;
        rows.push_back(selected_row(
            ftxui::hbox({
                ftxui::text(selected ? ">" : " ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
                ftxui::text(pane.active ? "*" : " ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
                ftxui::text(std::to_string(pane.index)) |
                    ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 4),
                ftxui::text(pane.command) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 12),
                ftxui::text(pane.current_path) | ftxui::flex,
            }),
            selected,
            focused));
    }
    return ftxui::vbox(std::move(rows));
}

ftxui::Element render_snapshots_body(const lazytmux::AppState& state,
                                     const lazytmux::panels::SnapshotsPanel& panel,
                                     bool focused) {
    ftxui::Elements rows;
    add_filter_row(rows, state, lazytmux::PanelKind::kSnapshots);

    const auto visible = panel.visible_snapshots();
    if (visible.empty()) {
        rows.push_back(ftxui::text(state.snapshots().empty() ? "No snapshots" : "No matching snapshots") |
                       ftxui::center);
        return ftxui::vbox(std::move(rows));
    }

    rows.reserve(rows.size() + visible.size());
    for (const auto& row : visible) {
        const auto& snapshot = *row.item;
        const bool selected =
            panel.selected_snapshot().has_value() && *panel.selected_snapshot() == snapshot.path;
        rows.push_back(selected_row(
            ftxui::hbox({
                ftxui::text(selected ? ">" : " ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
                ftxui::text(lazytmux::snapshots::snapshot_label(snapshot)) | ftxui::flex,
                ftxui::text(snapshot.path.filename().string()) |
                    ftxui::size(ftxui::WIDTH, ftxui::LESS_THAN, 36),
            }),
            selected,
            focused));
    }
    return ftxui::vbox(std::move(rows));
}

lazytmux::ui::PanelSpec main_spec() {
    return lazytmux::ui::PanelSpec{
        .id = lazytmux::ui::PanelId{"main"},
        .render = [](bool) { return lazytmux::ansi::render(kDemoCapture); },
        .handle_key = ignored_key,
    };
}

void bind_focus_key(lazytmux::ui::App& app, char key, std::string panel_id) {
    namespace ui = lazytmux::ui;
    (void)app.keymap().bind(ui::KeyScope::global(),
                            ui::KeyChord::single(ui::Key::character(key)),
                            ui::FocusPanel{.id = std::move(panel_id)});
}

lazytmux::ui::popups::HelpPopup help_popup() {
    namespace ui = lazytmux::ui;
    namespace popups = lazytmux::ui::popups;
    return popups::HelpPopup{popups::HelpPopupConfig{
        .popup =
            ui::PopupConfig{
                .id = "help",
                .title = "Keybindings",
                .cancel_enabled = true,
                .cancel_action = std::nullopt,
                .sizing = ui::PopupSizing{.width = 76, .height = 18},
            },
        .commands =
            {
                popups::HelpCommand{.scope = "", .key = "q", .description = "quit"},
                popups::HelpCommand{.scope = "", .key = "?", .description = "open keybindings"},
                popups::HelpCommand{.scope = "", .key = "Tab", .description = "focus next panel"},
                popups::HelpCommand{.scope = "", .key = "Shift-Tab",
                                    .description = "focus previous panel"},
                popups::HelpCommand{.scope = "", .key = "0", .description = "focus pane capture"},
                popups::HelpCommand{.scope = "", .key = "1", .description = "focus status"},
                popups::HelpCommand{.scope = "", .key = "2", .description = "focus sessions"},
                popups::HelpCommand{.scope = "", .key = "3", .description = "focus windows"},
                popups::HelpCommand{.scope = "", .key = "4", .description = "focus panes"},
                popups::HelpCommand{.scope = "", .key = "5", .description = "focus snapshots"},
                popups::HelpCommand{.scope = "lists", .key = "f or /",
                                    .description = "enter filter"},
                popups::HelpCommand{.scope = "lists", .key = "Esc",
                                    .description = "leave filter or close popup"},
                popups::HelpCommand{.scope = "lists", .key = "Up/Down",
                                    .description = "move selection"},
                popups::HelpCommand{.scope = "lists", .key = "Home/End",
                                    .description = "jump to first or last item"},
                popups::HelpCommand{.scope = "lists", .key = "PageUp/PageDown",
                                    .description = "move by a page"},
            },
        .empty_text = "No commands",
        .visible_rows = 12,
    }};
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
            return std::move(it->element);
        };

        auto focused = [&](std::string_view id) {
            const auto it = std::ranges::find_if(panels, [&](const ui::RenderedPanel& panel) {
                return panel.id.as_str() == id;
            });
            return it != panels.end() && it->focused;
        };

        auto windowed = [&](std::string_view title, std::string_view id) {
            const bool is_focused = focused(id);
            auto title_element = ftxui::text(std::string{title});
            auto border_color = std::optional<ftxui::Color>{};
            if (is_focused) {
                title_element = title_element | ftxui::color(ftxui::Color::GreenLight);
                border_color = ftxui::Color::GreenLight;
            }
            return titled_border(
                std::move(title_element), take(id) | ftxui::flex, border_color);
        };

        auto list_window = [&](std::string_view title, std::string_view id) {
            return windowed(title, id) | ftxui::size(ftxui::HEIGHT, ftxui::GREATER_THAN, 8) |
                   ftxui::flex;
        };

        auto command_log =
            ftxui::window(
                ftxui::text("Command log"),
                ftxui::text("  tmux capture-pane -p -t %1 -S -"),
                ftxui::LIGHT) |
            ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, 3);

        auto footer = ftxui::hbox({
            ftxui::text("Focus: tab/0-5"),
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
                           windowed("[1]-Status", "status") |
                               ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, 4),
                           list_window("[2]-Sessions", "sessions"),
                           list_window("[3]-Windows", "windows"),
                           list_window("[4]-Panes", "panes"),
                           list_window("[5]-Snapshots", "snapshots"),
                       }) |
                       ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 54);

        auto detail = ftxui::vbox({
            windowed("[0]-Pane Capture", "main") | ftxui::flex,
            std::move(command_log),
        });

        return ftxui::vbox({
            ftxui::hbox({std::move(sidebar), std::move(detail) | ftxui::flex}) | ftxui::flex,
            std::move(footer),
        });
    };
}

}  // namespace

int main() {
    namespace panels = lazytmux::panels;
    namespace ui = lazytmux::ui;

    lazytmux::AppState state;
    load_fake_state(state);

    panels::SessionsPanel sessions{state};
    panels::WindowsPanel windows{state};
    panels::PanesPanel panes{state};
    panels::SnapshotsPanel snapshots{state};
    auto help = help_popup();

    ui::App app;
    app.register_panel(status_summary_spec());
    app.register_panel(body_panel_spec("sessions", sessions, [&](bool focused) {
        return render_sessions_body(state, sessions, focused);
    }));
    app.register_panel(body_panel_spec("windows", windows, [&](bool focused) {
        return render_windows_body(state, windows, focused);
    }));
    app.register_panel(body_panel_spec("panes", panes, [&](bool focused) {
        return render_panes_body(state, panes, focused);
    }));
    app.register_panel(body_panel_spec("snapshots", snapshots, [&](bool focused) {
        return render_snapshots_body(state, snapshots, focused);
    }));
    app.register_panel(main_spec());
    app.register_popup(popup_spec(help));
    app.set_panel_layout(lazygit_layout());

    (void)app.keymap().bind(ui::KeyScope::global(), ui::KeyChord::single(ui::Key::character('q')),
                            ui::Quit{});
    (void)app.keymap().bind(ui::KeyScope::global(),
                            ui::KeyChord::single(ui::Key::named(ui::KeyCode::kTab)),
                            ui::FocusNext{});
    (void)app.keymap().bind(ui::KeyScope::global(),
                            ui::KeyChord::single(ui::Key::named(ui::KeyCode::kTab, true)),
                            ui::FocusPrevious{});
    (void)app.keymap().bind(ui::KeyScope::global(), ui::KeyChord::single(ui::Key::character('?')),
                            ui::OpenPopup{.id = "help"});
    bind_focus_key(app, '0', "main");
    bind_focus_key(app, '1', "status");
    bind_focus_key(app, '2', "sessions");
    bind_focus_key(app, '3', "windows");
    bind_focus_key(app, '4', "panes");
    bind_focus_key(app, '5', "snapshots");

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
