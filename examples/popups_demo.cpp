#include <lazytmux/ui/app.hpp>
#include <lazytmux/ui/popups/confirm.hpp>
#include <lazytmux/ui/popups/help.hpp>
#include <lazytmux/ui/popups/input.hpp>
#include <lazytmux/ui/popups/list_picker.hpp>

#include <ftxui/component/component.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/screen/terminal.hpp>

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

std::int64_t now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

template <typename Popup>
lazytmux::ui::PopupSpec popup_spec(Popup& popup) {
    return lazytmux::ui::PopupSpec{
        .id = popup.id(),
        .render = [&popup](bool focused) { return popup.render(focused); },
        .handle_key = [&popup](const lazytmux::ui::Key& key) { return popup.handle_key(key); },
    };
}

lazytmux::ui::PanelSpec demo_panel() {
    namespace ui = lazytmux::ui;
    return ui::PanelSpec{
        .id = ui::PanelId{"popups"},
        .render =
            [](bool focused) {
                return ftxui::vbox({
                    ftxui::text(std::string{focused ? "* " : "  "} + "Popup demo") |
                        ftxui::bold,
                    ftxui::separator(),
                    ftxui::text("c opens confirm"),
                    ftxui::text("? opens help"),
                    ftxui::text("q quits"),
                });
            },
        .handle_key = [](const ui::Key&) -> std::optional<ui::Action> { return std::nullopt; },
    };
}

lazytmux::ui::popups::ConfirmPopup confirm_popup() {
    namespace ui = lazytmux::ui;
    namespace popups = lazytmux::ui::popups;
    return popups::ConfirmPopup{popups::ConfirmPopupConfig{
        .popup =
            ui::PopupConfig{
                .id = "confirm",
                .title = "Confirm",
                .cancel_enabled = true,
                .cancel_action = std::nullopt,
                .sizing = ui::PopupSizing{.width = 64, .height = 12},
            },
        .prompt = "Start the popup chain?",
        .yes_action = ui::OpenPopup{.id = "input"},
        .no_action = ui::ShowNotification{.tag = "popup-demo", .message = "Cancelled"},
        .initial_selection = popups::ConfirmSelection::kNo,
    }};
}

lazytmux::ui::popups::InputPopup input_popup() {
    namespace ui = lazytmux::ui;
    namespace popups = lazytmux::ui::popups;
    return popups::InputPopup{popups::InputPopupConfig{
        .popup =
            ui::PopupConfig{
                .id = "input",
                .title = "Name",
                .cancel_enabled = true,
                .cancel_action = std::nullopt,
                .sizing = ui::PopupSizing{.width = 64, .height = 12},
            },
        .prompt = "Type a label for the follow-up picker",
        .initial_value = "",
        .empty_submit_policy = popups::EmptySubmitPolicy::kAllow,
        .submit = [](std::string) { return ui::OpenPopup{.id = "picker"}; },
        .completer = [](std::string_view value) -> std::optional<std::string> {
            if (value == "de") {
                return "demo";
            }
            return std::nullopt;
        },
    }};
}

lazytmux::ui::popups::ListPickerPopup<std::string> picker_popup() {
    namespace ui = lazytmux::ui;
    namespace popups = lazytmux::ui::popups;
    return popups::ListPickerPopup<std::string>{popups::ListPickerPopupConfig<std::string>{
        .popup =
            ui::PopupConfig{
                .id = "picker",
                .title = "Pick",
                .cancel_enabled = true,
                .cancel_action = std::nullopt,
                .sizing = ui::PopupSizing{.width = 70, .height = 14},
            },
        .choices =
            {
                popups::Choice<std::string>{.id = "dev",
                                            .value = "dev",
                                            .label = "dev",
                                            .description = "attached"},
                popups::Choice<std::string>{.id = "ops",
                                            .value = "ops",
                                            .label = "ops",
                                            .description = "detached"},
                popups::Choice<std::string>{.id = "scratch",
                                            .value = "scratch",
                                            .label = "scratch",
                                            .description = "temporary"},
            },
        .filter_mode = popups::FilterMode::kEnabled,
        .empty_text = "No choices",
        .submit =
            [](const std::string& value) {
                return ui::ShowNotification{.tag = "popup-demo",
                                            .message = "Picked " + value};
            },
    }};
}

lazytmux::ui::popups::HelpPopup help_popup() {
    namespace ui = lazytmux::ui;
    namespace popups = lazytmux::ui::popups;
    return popups::HelpPopup{popups::HelpPopupConfig{
        .popup =
            ui::PopupConfig{
                .id = "help",
                .title = "Help",
                .cancel_enabled = true,
                .cancel_action = std::nullopt,
                .sizing = ui::PopupSizing{.width = 74, .height = 16},
            },
        .commands =
            {
                popups::HelpCommand{.scope = "", .key = "q", .description = "quit"},
                popups::HelpCommand{.scope = "", .key = "?", .description = "open help"},
                popups::HelpCommand{.scope = "popups", .key = "c",
                                    .description = "start popup chain"},
                popups::HelpCommand{.scope = "input", .key = "Tab",
                                    .description = "complete demo label"},
            },
        .empty_text = "No commands",
        .visible_rows = 8,
    }};
}

}  // namespace

int main() {
    namespace ui = lazytmux::ui;

    ui::App app;
    app.register_panel(demo_panel());

    auto confirm = confirm_popup();
    auto input = input_popup();
    auto picker = picker_popup();
    auto help = help_popup();

    app.register_popup(popup_spec(confirm));
    app.register_popup(popup_spec(input));
    app.register_popup(popup_spec(picker));
    app.register_popup(popup_spec(help));

    (void)app.keymap().bind(ui::KeyScope::global(), ui::KeyChord::single(ui::Key::character('q')),
                            ui::Quit{});
    (void)app.keymap().bind(ui::KeyScope::global(), ui::KeyChord::single(ui::Key::character('c')),
                            ui::OpenPopup{.id = "confirm"});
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
