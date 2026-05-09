#include <lazytmux/ui/app.hpp>

#include <ftxui/component/component.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/screen/terminal.hpp>

#include <chrono>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

std::int64_t now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

ftxui::Element panel_body(std::string title, bool focused, std::initializer_list<std::string> rows) {
    std::vector<ftxui::Element> elements{
        ftxui::text((focused ? "* " : "  ") + std::move(title)) | ftxui::bold,
        ftxui::separator(),
    };
    for (const auto& row : rows) {
        elements.push_back(ftxui::text(row));
    }
    return ftxui::vbox(std::move(elements));
}

lazytmux::ui::PanelSpec sessions_panel() {
    namespace ui = lazytmux::ui;
    return ui::PanelSpec{
        .id = ui::PanelId{"sessions"},
        .render =
            [](bool focused) {
                return panel_body("Sessions", focused, {"dev  4w  attached", "ops  2w",
                                                        "notes  3w"});
            },
        .handle_key =
            [](const ui::Key& key) -> std::optional<ui::Action> {
                if (key == ui::Key::character('r')) {
                    return ui::ShowNotification{.tag = "refresh", .message = "Refresh requested"};
                }
                return std::nullopt;
            },
    };
}

lazytmux::ui::PanelSpec details_panel() {
    namespace ui = lazytmux::ui;
    return ui::PanelSpec{
        .id = ui::PanelId{"details"},
        .render =
            [](bool focused) {
                return panel_body("Details", focused,
                                  {"Selected: dev", "Windows: 4", "Attached: yes"});
            },
        .handle_key = [](const ui::Key&) -> std::optional<ui::Action> { return std::nullopt; },
    };
}

lazytmux::ui::PopupSpec help_popup() {
    namespace ui = lazytmux::ui;
    return ui::PopupSpec{
        .id = "help",
        .render =
            [](bool) {
                return ftxui::vbox({
                    ftxui::text("Help") | ftxui::bold,
                    ftxui::separator(),
                    ftxui::text("Tab / Shift-Tab: focus"),
                    ftxui::text("r: notify"),
                    ftxui::text("?: close help"),
                    ftxui::text("q: quit"),
                });
            },
        .handle_key =
            [](const ui::Key& key) -> std::optional<ui::Action> {
                if (key == ui::Key::character('?') || key == ui::Key::named(ui::KeyCode::kEscape)) {
                    return ui::ClosePopup{.id = "help"};
                }
                return std::nullopt;
            },
    };
}

}  // namespace

int main() {
    namespace ui = lazytmux::ui;

    ui::App app;
    app.register_panel(sessions_panel());
    app.register_panel(details_panel());
    app.register_popup(help_popup());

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
