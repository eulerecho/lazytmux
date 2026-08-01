#include <lazytmux/frecency_rank.hpp>
#include <lazytmux/panels/sessions.hpp>

#include <algorithm>
#include <string>
#include <utility>

namespace lazytmux::panels {

namespace {

constexpr PanelKind kPanel = PanelKind::kSessions;
constexpr int kPageRows = 8;

bool is_filter_entry_key(const ui::Key& key) {
    return key == ui::Key::character('/') || key == ui::Key::character('f');
}

}  // namespace

SessionsPanel::SessionsPanel(AppState& state, tmux::CommandRunner runner, tmux::RunConfig config)
    : state_(&state), runner_(std::move(runner)), config_(std::move(config)) {}

void SessionsPanel::set_frecency_index(frecency::Index index, std::int64_t now) {
    frecency_index_ = std::move(index);
    frecency_now_ = now;
}

Result<void> SessionsPanel::refresh() {
    auto sessions = tmux::list_sessions(runner_, config_);
    if (!sessions.has_value()) {
        if (sessions.error().kind() == ErrorKind::kPending) {
            return {};
        }
        auto error = std::move(sessions).error();
        state_->set_refresh_error(kPanel, error);
        return std::unexpected(std::move(error));
    }

    if (frecency_index_.has_value()) {
        const auto ranked = frecency::rank_sessions(*frecency_index_, *sessions, frecency_now_);
        sessions->clear();
        sessions->reserve(ranked.size());
        for (const auto& ranked_session : ranked) {
            sessions->push_back(ranked_session.session);
        }
    }

    state_->replace_sessions(std::move(*sessions));
    repair_selection();
    state_->clear_refresh_error(kPanel);
    return {};
}

std::optional<ui::Action> SessionsPanel::handle_key(const ui::Key& key) {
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

ftxui::Element SessionsPanel::render(bool focused) const {
    return ftxui::vbox({
        ui::render_panel_title("Sessions", focused),
        render_body(focused) | ftxui::flex,
    });
}

ftxui::Element SessionsPanel::render_body(bool focused) const {
    const auto visible = visible_sessions();
    std::vector<ftxui::Element> rows;

    if (visible.empty()) {
        rows.push_back(ftxui::text(state_->sessions().empty() ? "No sessions (n: create)"
                                                              : "No matching sessions") |
                       ftxui::center);
    } else {
        rows.reserve(visible.size());
        for (const auto& row : visible) {
            const auto& session = *row.item;
            const bool selected = state_->selected_session().has_value() &&
                                  *state_->selected_session() == session.name;
            auto line = ftxui::hbox({
                ftxui::text(selected ? ">" : " ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
                ftxui::text(session.attached ? "*" : " ") |
                    ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
                ftxui::text(std::string{session.name.as_str()}) | ftxui::flex,
                ftxui::text(std::to_string(session.windows) + "w") |
                    ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 6),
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

std::vector<ui::FilteredItem<tmux::Session>> SessionsPanel::visible_sessions() const {
    return ui::filtered_items<tmux::Session>(
        state_->sessions(), state_->filter(kPanel), [](const tmux::Session& session) {
            return std::string_view{session.name.as_str()};
        });
}

void SessionsPanel::repair_selection() {
    const auto visible = visible_sessions();
    if (visible.empty()) {
        state_->clear_selection(kPanel);
    } else if (!std::ranges::any_of(visible, [&](const auto& row) {
                   return state_->selected_session() == row.item->name;
               })) {
        (void)state_->select_session(visible.front().item->name);
    }
}

bool SessionsPanel::move_selection(int delta, bool wrap) {
    const auto visible = visible_sessions();
    if (visible.empty()) {
        return false;
    }

    auto index = 0;
    if (state_->selected_session().has_value()) {
        const auto it = std::ranges::find_if(visible, [&](const auto& row) {
            return row.item->name == *state_->selected_session();
        });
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
    return state_->select_session(visible[static_cast<std::size_t>(next)].item->name);
}

bool SessionsPanel::jump_selection(bool last) {
    const auto visible = visible_sessions();
    if (visible.empty()) {
        return false;
    }
    const auto& row = last ? visible.back() : visible.front();
    return state_->select_session(row.item->name);
}

}  // namespace lazytmux::panels
