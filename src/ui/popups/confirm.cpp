#include <lazytmux/ui/popups/confirm.hpp>

#include <utility>

namespace lazytmux::ui::popups {

ConfirmPopup::ConfirmPopup(ConfirmPopupConfig config)
    : state_(std::move(config.popup)),
      prompt_(std::move(config.prompt)),
      yes_action_(std::move(config.yes_action)),
      no_action_(std::move(config.no_action)),
      selected_(config.initial_selection) {}

const std::string& ConfirmPopup::id() const noexcept {
    return state_.id();
}

ConfirmSelection ConfirmPopup::selected() const noexcept {
    return selected_;
}

bool ConfirmPopup::closed() const noexcept {
    return state_.closed();
}

PopupResult ConfirmPopup::handle_key(const Key& key) {
    if (closed()) {
        return PopupResult::handled_only();
    }
    if (auto common = state_.handle_common_key(key); common.handled) {
        return common;
    }

    if (key == Key::named(KeyCode::kArrowLeft) || key == Key::named(KeyCode::kArrowRight) ||
        key == Key::named(KeyCode::kTab)) {
        toggle();
        return PopupResult::handled_only();
    }
    if (key == Key::named(KeyCode::kEnter)) {
        if (selected_ == ConfirmSelection::kYes) {
            return state_.submit(yes_action_);
        }
        return state_.submit(no_action_);
    }
    return PopupResult::unhandled();
}

ftxui::Element ConfirmPopup::render(bool focused) const {
    auto no = ftxui::text(" No ");
    auto yes = ftxui::text(" Yes ");
    if (selected_ == ConfirmSelection::kNo) {
        no = no | ftxui::bgcolor(theme_color(state_.theme().selected_bg));
    } else {
        yes = yes | ftxui::bgcolor(theme_color(state_.theme().selected_bg));
    }

    return state_.render_frame(ftxui::vbox({
                                   ftxui::paragraph(prompt_),
                                   ftxui::filler(),
                                   ftxui::hbox({
                                       ftxui::filler(),
                                       std::move(no),
                                       ftxui::text("  "),
                                       std::move(yes),
                                       ftxui::filler(),
                                   }),
                               }),
                               focused);
}

void ConfirmPopup::toggle() {
    selected_ = selected_ == ConfirmSelection::kNo ? ConfirmSelection::kYes : ConfirmSelection::kNo;
}

}  // namespace lazytmux::ui::popups
