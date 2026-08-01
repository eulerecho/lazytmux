#pragma once

#include <lazytmux/ui/action.hpp>
#include <lazytmux/ui/popup.hpp>

#include <cstddef>
#include <ftxui/dom/elements.hpp>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

/// @file
/// @brief One-line input popup.

namespace lazytmux::ui::popups {

enum class EmptySubmitPolicy {
    kReject,
    kAllow,
};

using InputSubmit = std::function<Action(std::string)>;
using InputCompleter = std::function<std::optional<std::string>(std::string_view)>;

struct InputPopupConfig {
    PopupConfig popup;
    std::string prompt;
    std::string initial_value;
    EmptySubmitPolicy empty_submit_policy{EmptySubmitPolicy::kReject};
    InputSubmit submit;
    InputCompleter completer;
};

class InputPopup {
public:
    explicit InputPopup(InputPopupConfig config);

    [[nodiscard]] const std::string& id() const noexcept;
    [[nodiscard]] const std::string& value() const noexcept;
    /// @brief Byte offset at a grapheme boundary in the UTF-8 value.
    [[nodiscard]] std::size_t cursor() const noexcept;
    [[nodiscard]] bool closed() const noexcept;

    [[nodiscard]] PopupResult handle_key(const Key& key);
    /// @brief Insert literal text at the cursor, sanitized to one valid UTF-8 line.
    void insert_text(std::string_view text);
    /// @brief Replace the editable line and place the cursor at its end.
    void set_value(std::string_view text);
    [[nodiscard]] ftxui::Element render(bool focused) const;

private:
    void move_cursor_left();
    void move_cursor_right();
    void backspace();
    void delete_at_cursor();
    void clear();
    void delete_previous_word();

    PopupState state_;
    std::string prompt_;
    std::string value_;
    std::size_t cursor_{};
    EmptySubmitPolicy empty_submit_policy_{EmptySubmitPolicy::kReject};
    InputSubmit submit_;
    InputCompleter completer_;
};

}  // namespace lazytmux::ui::popups
