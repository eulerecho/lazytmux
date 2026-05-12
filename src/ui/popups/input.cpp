#include <lazytmux/ui/popups/input.hpp>

#include <algorithm>
#include <cctype>
#include <utility>

namespace lazytmux::ui::popups {

namespace {

bool is_space(char ch) {
    return std::isspace(static_cast<unsigned char>(ch)) != 0;
}

}  // namespace

InputPopup::InputPopup(InputPopupConfig config)
    : state_(std::move(config.popup)),
      prompt_(std::move(config.prompt)),
      value_(std::move(config.initial_value)),
      cursor_(value_.size()),
      empty_submit_policy_(config.empty_submit_policy),
      submit_(std::move(config.submit)),
      completer_(std::move(config.completer)) {}

const std::string& InputPopup::id() const noexcept {
    return state_.id();
}

const std::string& InputPopup::value() const noexcept {
    return value_;
}

std::size_t InputPopup::cursor() const noexcept {
    return cursor_;
}

bool InputPopup::closed() const noexcept {
    return state_.closed();
}

PopupResult InputPopup::handle_key(const Key& key) {
    if (closed()) {
        return PopupResult::handled_only();
    }
    if (auto common = state_.handle_common_key(key); common.handled) {
        return common;
    }

    if (key.code == KeyCode::kChar && !key.ctrl && key.ch != '\0') {
        insert_text(std::string_view{&key.ch, 1});
        return PopupResult::handled_only();
    }
    if (key == Key::named(KeyCode::kArrowLeft)) {
        move_cursor_left();
        return PopupResult::handled_only();
    }
    if (key == Key::named(KeyCode::kArrowRight)) {
        move_cursor_right();
        return PopupResult::handled_only();
    }
    if (key == Key::named(KeyCode::kBackspace)) {
        backspace();
        return PopupResult::handled_only();
    }
    if (key == Key::named(KeyCode::kDelete)) {
        delete_at_cursor();
        return PopupResult::handled_only();
    }
    if (key == Key::character('u', true)) {
        clear();
        return PopupResult::handled_only();
    }
    if (key == Key::character('w', true)) {
        delete_previous_word();
        return PopupResult::handled_only();
    }
    if (key == Key::named(KeyCode::kTab) && completer_) {
        if (auto replacement = completer_(value_); replacement.has_value()) {
            value_ = std::move(*replacement);
            cursor_ = value_.size();
        }
        return PopupResult::handled_only();
    }
    if (key == Key::named(KeyCode::kEnter)) {
        if (value_.empty() && empty_submit_policy_ == EmptySubmitPolicy::kReject) {
            return PopupResult::handled_only();
        }
        return state_.submit(submit_(value_));
    }
    return PopupResult::unhandled();
}

void InputPopup::insert_text(std::string_view text) {
    value_.insert(cursor_, text);
    cursor_ += text.size();
}

ftxui::Element InputPopup::render(bool focused) const {
    return state_.render_frame(ftxui::vbox({
                                   ftxui::paragraph(prompt_),
                                   ftxui::separator(),
                                   ftxui::text("> " + value_),
                               }),
                               focused);
}

void InputPopup::move_cursor_left() {
    if (cursor_ > 0) {
        --cursor_;
    }
}

void InputPopup::move_cursor_right() {
    cursor_ = std::min(cursor_ + 1, value_.size());
}

void InputPopup::backspace() {
    if (cursor_ == 0) {
        return;
    }
    value_.erase(cursor_ - 1, 1);
    --cursor_;
}

void InputPopup::delete_at_cursor() {
    if (cursor_ >= value_.size()) {
        return;
    }
    value_.erase(cursor_, 1);
}

void InputPopup::clear() {
    value_.clear();
    cursor_ = 0;
}

void InputPopup::delete_previous_word() {
    while (cursor_ > 0 && is_space(value_[cursor_ - 1])) {
        value_.erase(cursor_ - 1, 1);
        --cursor_;
    }
    while (cursor_ > 0 && !is_space(value_[cursor_ - 1])) {
        value_.erase(cursor_ - 1, 1);
        --cursor_;
    }
}

}  // namespace lazytmux::ui::popups
