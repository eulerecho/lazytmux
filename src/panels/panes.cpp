#include <lazytmux/panels/panes.hpp>

#include <algorithm>
#include <string>
#include <utility>

namespace lazytmux::panels {

namespace {

constexpr PanelKind kPanel = PanelKind::kPanes;
constexpr int kPageRows = 8;

bool is_filter_entry_key(const ui::Key& key) {
    return key == ui::Key::character('/') || key == ui::Key::character('f');
}

std::string pane_label(const tmux::Pane& pane) {
    return pane.command + " " + pane.current_path;
}

}  // namespace

PanesPanel::PanesPanel(AppState& state, tmux::CommandRunner runner, tmux::RunConfig config)
    : state_(&state), runner_(std::move(runner)), config_(std::move(config)) {}

Result<void> PanesPanel::refresh() {
    const auto& selected_window = state_->selected_window();
    if (!selected_window.has_value()) {
        state_->replace_panes({});
        state_->clear_refresh_error(kPanel);
        return {};
    }

    auto panes = tmux::list_panes(*selected_window, runner_, config_);
    if (!panes.has_value()) {
        if (panes.error().kind() == ErrorKind::kPending) {
            return {};
        }
        auto error = std::move(panes).error();
        state_->set_refresh_error(kPanel, error);
        return std::unexpected(std::move(error));
    }

    state_->replace_panes(std::move(*panes));
    repair_selection();
    state_->clear_refresh_error(kPanel);
    return {};
}

std::optional<ui::Action> PanesPanel::handle_key(const ui::Key& key) {
    auto& filter = state_->filter(kPanel);
    if (filter.is_active()) {
        (void)ui::apply_filter_key(filter, key);
        repair_selection();
        return std::nullopt;
    }
    if (is_filter_entry_key(key)) {
        filter.enter();
        return std::nullopt;
    }
    if (key == ui::Key::named(ui::KeyCode::kArrowDown)) {
        (void)move_selection(1, true);
        return std::nullopt;
    }
    if (key == ui::Key::named(ui::KeyCode::kArrowUp)) {
        (void)move_selection(-1, true);
        return std::nullopt;
    }
    if (key == ui::Key::named(ui::KeyCode::kPageDown)) {
        (void)move_selection(kPageRows, false);
        return std::nullopt;
    }
    if (key == ui::Key::named(ui::KeyCode::kPageUp)) {
        (void)move_selection(-kPageRows, false);
        return std::nullopt;
    }
    if (key == ui::Key::named(ui::KeyCode::kHome)) {
        (void)jump_selection(false);
        return std::nullopt;
    }
    if (key == ui::Key::named(ui::KeyCode::kEnd)) {
        (void)jump_selection(true);
        return std::nullopt;
    }
    return std::nullopt;
}

ftxui::Element PanesPanel::render(bool focused) const {
    return ftxui::vbox({
        ui::render_panel_title("Panes", focused),
        render_body(focused) | ftxui::flex,
    });
}

ftxui::Element PanesPanel::render_body(bool focused) const {
    const auto visible = visible_panes();
    std::vector<ftxui::Element> rows;

    if (!state_->selected_window().has_value()) {
        rows.push_back(ftxui::text("No selected window") | ftxui::center);
    } else if (visible.empty()) {
        rows.push_back(ftxui::text(state_->panes().empty() ? "No panes" : "No matching panes") |
                       ftxui::center);
    } else {
        rows.reserve(visible.size());
        for (const auto& row : visible) {
            const auto& pane = *row.item;
            const bool selected =
                state_->selected_pane().has_value() && *state_->selected_pane() == pane.id;
            auto line = ftxui::hbox({
                ftxui::text(selected ? ">" : " ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
                ftxui::text(pane.active ? "*" : " ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
                ftxui::text(std::to_string(pane.index)) |
                    ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 4),
                ftxui::text(pane.command) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 12),
                ftxui::text(pane.current_path) | ftxui::flex,
            });
            if (selected && focused) {
                line = std::move(line) | ftxui::bgcolor(ui::theme_color(state_->theme.selected_bg));
            }
            if (selected) {
                line = std::move(line) | ftxui::focus;
            }
            rows.push_back(std::move(line));
        }
    }

    std::vector<ftxui::Element> elements;
    if (state_->filter(kPanel).is_active() || !state_->filter(kPanel).buffer().empty()) {
        elements.push_back(ftxui::text("filter: " + std::string{state_->filter(kPanel).buffer()}) |
                           ftxui::dim);
    }
    elements.push_back(ui::render_scrollable_rows(std::move(rows)));
    if (const auto* error = state_->refresh_error(kPanel); error != nullptr) {
        elements.push_back(ui::render_footer("", error, state_->theme));
    }
    return ftxui::vbox(std::move(elements));
}

std::vector<ui::FilteredItem<tmux::Pane>> PanesPanel::visible_panes() const {
    return ui::filtered_items<tmux::Pane>(state_->panes(),
                                          state_->filter(kPanel),
                                          [](const tmux::Pane& pane) { return pane_label(pane); });
}

void PanesPanel::repair_selection() {
    const auto visible = visible_panes();
    if (visible.empty()) {
        state_->clear_selection(kPanel);
    } else if (!std::ranges::any_of(visible, [&](const auto& row) {
                   return state_->selected_pane() == row.item->id;
               })) {
        (void)state_->select_pane(visible.front().item->id);
    }
}

bool PanesPanel::move_selection(int delta, bool wrap) {
    const auto visible = visible_panes();
    if (visible.empty()) {
        return false;
    }

    auto index = 0;
    if (state_->selected_pane().has_value()) {
        const auto it = std::ranges::find_if(
            visible, [&](const auto& row) { return row.item->id == *state_->selected_pane(); });
        if (it != visible.end()) {
            index = static_cast<int>(std::distance(visible.begin(), it));
        }
    }

    const auto size = static_cast<int>(visible.size());
    auto next = index + delta;
    if (wrap) {
        next %= size;
        if (next < 0) {
            next += size;
        }
    } else {
        next = std::clamp(next, 0, size - 1);
    }
    return state_->select_pane(visible[static_cast<std::size_t>(next)].item->id);
}

bool PanesPanel::jump_selection(bool last) {
    const auto visible = visible_panes();
    if (visible.empty()) {
        return false;
    }
    const auto& row = last ? visible.back() : visible.front();
    return state_->select_pane(row.item->id);
}

}  // namespace lazytmux::panels
