#include <lazytmux/ui/popups/help.hpp>

#include <algorithm>
#include <tuple>
#include <utility>

namespace lazytmux::ui::popups {

namespace {

std::string scope_label(const std::string& scope) {
    if (scope.empty()) {
        return "global";
    }
    return scope;
}

}  // namespace

HelpPopup::HelpPopup(HelpPopupConfig config)
    : state_(std::move(config.popup)),
      commands_(std::move(config.commands)),
      empty_text_(std::move(config.empty_text)),
      visible_rows_(config.visible_rows) {
    std::ranges::sort(commands_, [](const HelpCommand& lhs, const HelpCommand& rhs) {
        return std::tuple{scope_label(lhs.scope), lhs.key, lhs.description} <
               std::tuple{scope_label(rhs.scope), rhs.key, rhs.description};
    });
}

const std::string& HelpPopup::id() const noexcept {
    return state_.id();
}

bool HelpPopup::closed() const noexcept {
    return state_.closed();
}

std::size_t HelpPopup::scroll_offset() const noexcept {
    return scroll_offset_;
}

const std::vector<HelpCommand>& HelpPopup::commands() const noexcept {
    return commands_;
}

PopupResult HelpPopup::handle_key(const Key& key) {
    if (closed()) {
        return PopupResult::handled_only();
    }
    if (auto common = state_.handle_common_key(key); common.handled) {
        return common;
    }

    if (key == Key::named(KeyCode::kArrowDown)) {
        scroll_by(1);
        return PopupResult::handled_only();
    }
    if (key == Key::named(KeyCode::kArrowUp)) {
        scroll_by(-1);
        return PopupResult::handled_only();
    }
    if (key == Key::named(KeyCode::kPageDown)) {
        scroll_by(static_cast<int>(visible_rows_));
        return PopupResult::handled_only();
    }
    if (key == Key::named(KeyCode::kPageUp)) {
        scroll_by(-static_cast<int>(visible_rows_));
        return PopupResult::handled_only();
    }
    if (key == Key::named(KeyCode::kHome)) {
        scroll_offset_ = 0;
        return PopupResult::handled_only();
    }
    if (key == Key::named(KeyCode::kEnd)) {
        scroll_offset_ = max_scroll_offset();
        return PopupResult::handled_only();
    }
    return PopupResult::unhandled();
}

ftxui::Element HelpPopup::render(bool focused) const {
    const auto all_rows = rows();
    std::vector<ftxui::Element> rendered;

    if (all_rows.empty()) {
        rendered.push_back(ftxui::text(empty_text_));
    } else {
        const auto end = std::min(all_rows.size(), scroll_offset_ + visible_rows_);
        for (std::size_t i = scroll_offset_; i < end; ++i) {
            const auto& row = all_rows[i];
            if (row.group) {
                rendered.push_back(ftxui::text(scope_label(row.scope)) | ftxui::bold |
                                   ftxui::color(theme_color(state_.theme().header_text)));
            } else {
                rendered.push_back(ftxui::hbox({
                    ftxui::text(row.key) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 16),
                    ftxui::text(row.description) | ftxui::flex,
                }));
            }
        }
    }

    return state_.render_frame(ftxui::vbox(std::move(rendered)), focused);
}

std::vector<HelpPopup::Row> HelpPopup::rows() const {
    std::vector<Row> result;
    std::string previous_scope;
    bool first = true;
    for (const auto& command : commands_) {
        if (first || command.scope != previous_scope) {
            result.push_back(Row{
                .group = true,
                .scope = command.scope,
                .key = "",
                .description = "",
            });
            previous_scope = command.scope;
            first = false;
        }
        result.push_back(Row{
            .group = false,
            .scope = command.scope,
            .key = command.key,
            .description = command.description,
        });
    }
    return result;
}

std::size_t HelpPopup::max_scroll_offset() const {
    const auto row_count = rows().size();
    if (row_count <= visible_rows_) {
        return 0;
    }
    return row_count - visible_rows_;
}

void HelpPopup::scroll_by(int delta) {
    if (delta < 0) {
        const auto amount = static_cast<std::size_t>(-delta);
        scroll_offset_ = amount > scroll_offset_ ? 0 : scroll_offset_ - amount;
    } else {
        scroll_offset_ += static_cast<std::size_t>(delta);
    }
    clamp_scroll();
}

void HelpPopup::clamp_scroll() {
    scroll_offset_ = std::min(scroll_offset_, max_scroll_offset());
}

}  // namespace lazytmux::ui::popups
