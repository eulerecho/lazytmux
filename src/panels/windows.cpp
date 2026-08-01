#include <lazytmux/panels/windows.hpp>

#include <algorithm>
#include <string>
#include <utility>

namespace lazytmux::panels {

namespace {

constexpr PanelKind kPanel = PanelKind::kWindows;
constexpr int kPageRows = 8;

bool is_filter_entry_key(const ui::Key& key) {
    return key == ui::Key::character('/') || key == ui::Key::character('f');
}

std::string window_label(const tmux::Window& window) {
    return std::to_string(window.index) + ":" + window.name;
}

}  // namespace

WindowsPanel::WindowsPanel(AppState& state, tmux::CommandRunner runner, tmux::RunConfig config)
    : state_(&state), runner_(std::move(runner)), config_(std::move(config)) {}

Result<void> WindowsPanel::refresh() {
    const auto& selected_session = state_->selected_session();
    if (!selected_session.has_value()) {
        state_->replace_windows({});
        state_->clear_refresh_error(kPanel);
        return {};
    }

    auto windows = tmux::list_windows(*selected_session, runner_, config_);
    if (!windows.has_value()) {
        if (windows.error().kind() == ErrorKind::kPending) {
            return {};
        }
        auto error = std::move(windows).error();
        state_->set_refresh_error(kPanel, error);
        return std::unexpected(std::move(error));
    }

    state_->replace_windows(std::move(*windows));
    repair_selection();
    state_->clear_refresh_error(kPanel);
    return {};
}

std::optional<ui::Action> WindowsPanel::handle_key(const ui::Key& key) {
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

ftxui::Element WindowsPanel::render(bool focused) const {
    return ftxui::vbox({
        ui::render_panel_title("Windows", focused),
        render_body(focused) | ftxui::flex,
    });
}

ftxui::Element WindowsPanel::render_body(bool focused) const {
    const auto visible = visible_windows();
    std::vector<ftxui::Element> rows;

    if (!state_->selected_session().has_value()) {
        rows.push_back(ftxui::text("No selected session") | ftxui::center);
    } else if (visible.empty()) {
        rows.push_back(
            ftxui::text(state_->windows().empty() ? "No windows" : "No matching windows") |
            ftxui::center);
    } else {
        rows.reserve(visible.size());
        for (const auto& row : visible) {
            const auto& window = *row.item;
            const bool selected =
                state_->selected_window().has_value() && *state_->selected_window() == window.id;
            auto line = ftxui::hbox({
                ftxui::text(selected ? ">" : " ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
                ftxui::text(window.active ? "*" : " ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
                ftxui::text(window_label(window)) | ftxui::flex,
                ftxui::text(std::to_string(window.panes) + " panes") |
                    ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 10),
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

std::vector<ui::FilteredItem<tmux::Window>> WindowsPanel::visible_windows() const {
    return ui::filtered_items<tmux::Window>(
        state_->windows(), state_->filter(kPanel), [](const tmux::Window& window) {
            return std::string_view{window.name};
        });
}

void WindowsPanel::repair_selection() {
    const auto visible = visible_windows();
    if (visible.empty()) {
        state_->clear_selection(kPanel);
    } else if (!std::ranges::any_of(visible, [&](const auto& row) {
                   return state_->selected_window() == row.item->id;
               })) {
        (void)state_->select_window(visible.front().item->id);
    }
}

bool WindowsPanel::move_selection(int delta, bool wrap) {
    const auto visible = visible_windows();
    if (visible.empty()) {
        return false;
    }

    auto index = 0;
    if (state_->selected_window().has_value()) {
        const auto it = std::ranges::find_if(
            visible, [&](const auto& row) { return row.item->id == *state_->selected_window(); });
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
    return state_->select_window(visible[static_cast<std::size_t>(next)].item->id);
}

bool WindowsPanel::jump_selection(bool last) {
    const auto visible = visible_windows();
    if (visible.empty()) {
        return false;
    }
    const auto& row = last ? visible.back() : visible.front();
    return state_->select_window(row.item->id);
}

}  // namespace lazytmux::panels
