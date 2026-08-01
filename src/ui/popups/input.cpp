#include <lazytmux/text.hpp>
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
      value_(text::single_line(config.initial_value)),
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

    if (key.code == KeyCode::kText) {
        insert_text(key.text);
        return PopupResult::handled_only();
    }
    if (key.code == KeyCode::kChar && !key.ctrl && !key.alt && key.ch != '\0') {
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
    if (key == Key::named(KeyCode::kHome)) {
        cursor_ = 0;
        return PopupResult::handled_only();
    }
    if (key == Key::named(KeyCode::kEnd)) {
        cursor_ = value_.size();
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
            value_ = text::single_line(*replacement);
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

void InputPopup::insert_text(std::string_view value) {
    if (closed()) {
        return;
    }
    const auto sanitized = text::single_line(value);
    value_.insert(cursor_, sanitized);
    cursor_ += sanitized.size();
    const auto positions = text::boundaries(value_);
    cursor_ = *std::ranges::lower_bound(positions, cursor_);
}

ftxui::Element InputPopup::render(bool focused) const {
    const auto end = text::next(value_, cursor_);
    auto cursor =
        ftxui::text(cursor_ == value_.size() ? " " : value_.substr(cursor_, end - cursor_));
    if (focused) {
        cursor = cursor | ftxui::inverted | ftxui::focus;
    }
    auto editor = ftxui::hbox({ftxui::text(value_.substr(0, cursor_)),
                               std::move(cursor),
                               ftxui::text(value_.substr(end))}) |
                  ftxui::xframe | ftxui::flex;
    return state_.render_frame(ftxui::vbox({
                                   ftxui::paragraph(prompt_),
                                   ftxui::separator(),
                                   ftxui::hbox({ftxui::text("> "), std::move(editor)}) |
                                       ftxui::color(theme_color(state_.theme().prompt_accent)),
                               }) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, state_.sizing().width),
                               focused);
}

void InputPopup::move_cursor_left() {
    cursor_ = text::previous(value_, cursor_);
}

void InputPopup::move_cursor_right() {
    cursor_ = text::next(value_, cursor_);
}

void InputPopup::backspace() {
    if (cursor_ == 0) {
        return;
    }
    const auto start = text::previous(value_, cursor_);
    value_.erase(start, cursor_ - start);
    const auto positions = text::boundaries(value_);
    cursor_ = *std::ranges::lower_bound(positions, start);
}

void InputPopup::delete_at_cursor() {
    if (cursor_ >= value_.size()) {
        return;
    }
    value_.erase(cursor_, text::next(value_, cursor_) - cursor_);
    const auto positions = text::boundaries(value_);
    cursor_ = *std::ranges::lower_bound(positions, cursor_);
}

void InputPopup::clear() {
    value_.clear();
    cursor_ = 0;
}

void InputPopup::delete_previous_word() {
    const auto positions = text::boundaries(value_);
    auto it = std::ranges::lower_bound(positions, cursor_);
    while (it != positions.begin() && is_space(value_[*std::prev(it)])) {
        --it;
    }
    while (it != positions.begin() && !is_space(value_[*std::prev(it)])) {
        --it;
    }
    const auto start = *it;
    value_.erase(start, cursor_ - start);
    const auto remaining = text::boundaries(value_);
    cursor_ = *std::ranges::lower_bound(remaining, start);
}

}  // namespace lazytmux::ui::popups
