#include <lazytmux/ui/ftxui_key.hpp>

#include <utility>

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
    if (event.is_character()) {
        return Key::literal(event.character());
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
    const auto& raw = event.input();
    if (raw == "\b") {
        return Key::named(KeyCode::kBackspace);
    }
    if (raw == "\n") {
        return Key::named(KeyCode::kEnter);
    }
    if (raw.size() == 1 && raw[0] >= 1 && raw[0] <= 26) {
        return Key::character(static_cast<char>('a' + raw[0] - 1), true);
    }
    if (raw.size() == 2 && raw[0] == '\x1b') {
        if (raw[1] >= ' ' && raw[1] <= '~') {
            return Key::character(raw[1], false, true);
        }
        if (raw[1] >= 1 && raw[1] <= 26) {
            return Key::character(static_cast<char>('a' + raw[1] - 1), true, true);
        }
    }
    return std::nullopt;
}

std::optional<Key> InputDecoder::decode(const ftxui::Event& event) {
    if (event == ftxui::Event::Custom || event.is_mouse() || event.is_cursor_position() ||
        event.is_cursor_shape()) {
        return std::nullopt;
    }
    if (!pasting_ && event.input() == "\x1b[200~") {
        pasting_ = true;
        overflow_ = false;
        paste_.clear();
        return std::nullopt;
    }
    if (event.input() == "\x1b[201~") {
        if (!pasting_) {
            return std::nullopt;
        }
        pasting_ = false;
        return Key::literal(std::exchange(paste_, {}));
    }
    if (pasting_) {
        constexpr std::size_t kMaxPasteBytes = 64 * 1024;
        if (event.input().size() > kMaxPasteBytes - paste_.size()) {
            overflow_ = true;
            paste_.clear();
        }
        if (!overflow_) {
            paste_ += event.input();
        }
        return std::nullopt;
    }
    return key_from_ftxui(event);
}

}  // namespace lazytmux::ui
