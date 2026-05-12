#include <lazytmux/ui/popup.hpp>

#include <utility>

namespace lazytmux::ui {

PopupResult PopupResult::unhandled() {
    return PopupResult{.handled = false, .should_close = false, .action = std::nullopt};
}

PopupResult PopupResult::handled_only() {
    return PopupResult{.handled = true, .should_close = false, .action = std::nullopt};
}

PopupResult PopupResult::close() {
    return PopupResult{.handled = true, .should_close = true, .action = std::nullopt};
}

PopupResult PopupResult::emit(Action action, bool close_popup) {
    return PopupResult{
        .handled = true,
        .should_close = close_popup,
        .action = std::move(action),
    };
}

PopupState::PopupState(PopupConfig config) : config_(std::move(config)) {}

const std::string& PopupState::id() const noexcept {
    return config_.id;
}

const std::string& PopupState::title() const noexcept {
    return config_.title;
}

PopupSizing PopupState::sizing() const noexcept {
    return config_.sizing;
}

bool PopupState::closed() const noexcept {
    return closed_;
}

PopupResult PopupState::close() {
    if (closed_) {
        return PopupResult::handled_only();
    }
    closed_ = true;
    return PopupResult::close();
}

PopupResult PopupState::cancel() {
    if (closed_) {
        return PopupResult::handled_only();
    }
    if (!config_.cancel_enabled) {
        return PopupResult::unhandled();
    }
    closed_ = true;
    if (config_.cancel_action.has_value()) {
        return PopupResult::emit(std::move(*config_.cancel_action));
    }
    return PopupResult::close();
}

PopupResult PopupState::submit(Action action) {
    if (closed_) {
        return PopupResult::handled_only();
    }
    closed_ = true;
    return PopupResult::emit(std::move(action));
}

PopupResult PopupState::handle_common_key(const Key& key) {
    if (key == Key::named(KeyCode::kEscape) ||
        (key.code == KeyCode::kChar && key.ctrl && key.ch == 'c')) {
        return cancel();
    }
    return PopupResult::unhandled();
}

ftxui::Element PopupState::render_frame(ftxui::Element body, bool focused) const {
    auto content = ftxui::vbox({
        ftxui::text(config_.title) | ftxui::bold,
        ftxui::separator(),
        std::move(body) | ftxui::flex,
    });
    auto sized = std::move(content) |
                 ftxui::size(ftxui::WIDTH, ftxui::LESS_THAN, config_.sizing.width) |
                 ftxui::size(ftxui::HEIGHT, ftxui::LESS_THAN, config_.sizing.height);
    if (focused) {
        return std::move(sized) | ftxui::borderDouble;
    }
    return std::move(sized) | ftxui::border;
}

}  // namespace lazytmux::ui
