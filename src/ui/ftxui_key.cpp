#include <lazytmux/ui/ftxui_key.hpp>

namespace lazytmux::ui {

std::optional<Key> key_from_ftxui(const ftxui::Event& event) {
    if (event == ftxui::Event::CtrlU) {
        return Key::character('u', true);
    }
    if (event == ftxui::Event::CtrlW) {
        return Key::character('w', true);
    }
    if (event == ftxui::Event::CtrlC) {
        return Key::character('c', true);
    }
    if (event.is_character() && event.character().size() == 1) {
        return Key::character(event.character().front());
    }
    if (event == ftxui::Event::Tab) {
        return Key::named(KeyCode::kTab);
    }
    if (event == ftxui::Event::TabReverse) {
        return Key::named(KeyCode::kTab, true);
    }
    if (event == ftxui::Event::Return) {
        return Key::named(KeyCode::kEnter);
    }
    if (event == ftxui::Event::Escape) {
        return Key::named(KeyCode::kEscape);
    }
    if (event == ftxui::Event::Backspace) {
        return Key::named(KeyCode::kBackspace);
    }
    if (event == ftxui::Event::Delete) {
        return Key::named(KeyCode::kDelete);
    }
    if (event == ftxui::Event::PageUp) {
        return Key::named(KeyCode::kPageUp);
    }
    if (event == ftxui::Event::PageDown) {
        return Key::named(KeyCode::kPageDown);
    }
    if (event == ftxui::Event::Home) {
        return Key::named(KeyCode::kHome);
    }
    if (event == ftxui::Event::End) {
        return Key::named(KeyCode::kEnd);
    }
    if (event == ftxui::Event::ArrowUp) {
        return Key::named(KeyCode::kArrowUp);
    }
    if (event == ftxui::Event::ArrowDown) {
        return Key::named(KeyCode::kArrowDown);
    }
    if (event == ftxui::Event::ArrowLeft) {
        return Key::named(KeyCode::kArrowLeft);
    }
    if (event == ftxui::Event::ArrowRight) {
        return Key::named(KeyCode::kArrowRight);
    }
    return std::nullopt;
}

}  // namespace lazytmux::ui
