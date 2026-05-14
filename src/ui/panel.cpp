#include <lazytmux/ui/panel.hpp>

#include <string>
#include <utility>

namespace lazytmux::ui {

std::optional<KeyEvent> filter_key_event(const Key& key) {
    if (key.code == KeyCode::kChar) {
        return KeyEvent{.code = KeyEvent::Code::Char, .ch = key.ch, .ctrl = key.ctrl};
    }
    if (key.code == KeyCode::kBackspace) {
        return KeyEvent{.code = KeyEvent::Code::Backspace};
    }
    if (key.code == KeyCode::kEnter) {
        return KeyEvent{.code = KeyEvent::Code::Enter};
    }
    if (key.code == KeyCode::kEscape) {
        return KeyEvent{.code = KeyEvent::Code::Esc};
    }
    return std::nullopt;
}

bool apply_filter_key(FilterState& filter, const Key& key) {
    const auto event = filter_key_event(key);
    if (!event.has_value()) {
        return false;
    }
    return filter.handle_key(*event);
}

ftxui::Element render_footer(std::string_view fallback, const Error* error) {
    if (error != nullptr) {
        return ftxui::text("error: " + std::string{error->message()}) |
               ftxui::color(ftxui::Color::Red);
    }
    return ftxui::text(std::string{fallback}) | ftxui::dim;
}

ftxui::Element render_panel_title(std::string_view title, bool focused) {
    auto element = ftxui::text(std::string{title});
    if (focused) {
        return element | ftxui::bold | ftxui::inverted;
    }
    return element | ftxui::bold;
}

void CommandMetadata::add(std::string scope, std::string key, std::string description) {
    commands_.push_back(popups::HelpCommand{
        .scope = std::move(scope),
        .key = std::move(key),
        .description = std::move(description),
    });
}

std::span<const popups::HelpCommand> CommandMetadata::commands() const noexcept {
    return commands_;
}

std::vector<popups::HelpCommand> CommandMetadata::into_commands() && {
    return std::move(commands_);
}

}  // namespace lazytmux::ui
