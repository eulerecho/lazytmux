#pragma once

#include <lazytmux/ui/action.hpp>
#include <lazytmux/ui/popup.hpp>

#include <ftxui/dom/elements.hpp>
#include <string>

/// @file
/// @brief Yes/no confirmation popup.

namespace lazytmux::ui::popups {

enum class ConfirmSelection {
    kNo,
    kYes,
};

struct ConfirmPopupConfig {
    PopupConfig popup;
    std::string prompt;
    Action yes_action;
    Action no_action;
    ConfirmSelection initial_selection{ConfirmSelection::kNo};
};

class ConfirmPopup {
public:
    explicit ConfirmPopup(ConfirmPopupConfig config);

    [[nodiscard]] const std::string& id() const noexcept;
    [[nodiscard]] ConfirmSelection selected() const noexcept;
    [[nodiscard]] bool closed() const noexcept;

    [[nodiscard]] PopupResult handle_key(const Key& key);
    [[nodiscard]] ftxui::Element render(bool focused) const;

private:
    void toggle();

    PopupState state_;
    std::string prompt_;
    Action yes_action_;
    Action no_action_;
    ConfirmSelection selected_{ConfirmSelection::kNo};
};

}  // namespace lazytmux::ui::popups
