#include <lazytmux/ansi.hpp>
#include <lazytmux/ui/panel.hpp>
#include <lazytmux/views/main.hpp>

#include <algorithm>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lazytmux::views {

namespace {

constexpr PanelKind kPanel = PanelKind::kMain;

bool is_capture_context(const MainViewContext& context) {
    return context.source == PanelKind::kPanes || context.source == PanelKind::kMain;
}

std::string date_label(const snapshots::Timestamp& timestamp) {
    return std::format("{:04d}-{:02d}-{:02d}", timestamp.year, timestamp.month, timestamp.day);
}

std::string window_label(const tmux::Window& window) {
    return std::format("{}:{}", window.index, window.name);
}

ftxui::Element heading(const config::Theme& theme, std::string text) {
    return ftxui::text(std::move(text)) | ftxui::bold |
           ftxui::color(ui::theme_color(theme.header_text));
}

ftxui::Element dim_line(std::string text) {
    return ftxui::text(std::move(text)) | ftxui::dim;
}

const tmux::Session* selected_session(const AppState& state) {
    if (!state.selected_session().has_value()) {
        return nullptr;
    }
    const auto it = std::ranges::find_if(state.sessions(), [&](const tmux::Session& session) {
        return session.name == *state.selected_session();
    });
    return it == state.sessions().end() ? nullptr : &*it;
}

const tmux::Window* selected_window(const AppState& state) {
    if (!state.selected_window().has_value()) {
        return nullptr;
    }
    const auto it = std::ranges::find_if(state.windows(), [&](const tmux::Window& window) {
        return window.id == *state.selected_window();
    });
    return it == state.windows().end() ? nullptr : &*it;
}

std::size_t attached_client_count(const AppState& state, const tmux::SessionName& session) {
    return static_cast<std::size_t>(std::ranges::count_if(
        state.clients(), [&](const tmux::Client& client) { return client.session == session; }));
}

std::vector<const tmux::Pane*> panes_for_window(const AppState& state,
                                                const tmux::WindowId& window_id) {
    std::vector<const tmux::Pane*> panes;
    for (const auto& pane : state.panes()) {
        if (pane.window_id == window_id) {
            panes.push_back(&pane);
        }
    }
    return panes;
}

void append_pane_rows(ftxui::Elements& rows,
                      const std::vector<const tmux::Pane*>& panes,
                      const config::Theme& theme) {
    if (panes.empty()) {
        rows.push_back(dim_line("  No panes loaded"));
        return;
    }
    for (const auto* pane : panes) {
        auto line = ftxui::hbox({
            ftxui::text("  "),
            ftxui::text(pane->active ? "* " : "  ") |
                ftxui::color(ui::theme_color(theme.accent_info)),
            ftxui::text(std::to_string(pane->index)) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 4),
            ftxui::text(pane->command) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 14),
            ftxui::text(pane->current_path) | ftxui::flex,
        });
        rows.push_back(std::move(line));
    }
}

ftxui::Element render_session_overview(const AppState& state) {
    const auto* session = selected_session(state);
    if (session == nullptr) {
        return ftxui::text("No selected session") | ftxui::center;
    }

    ftxui::Elements rows;
    rows.push_back(heading(state.theme, std::string{session->name.as_str()}));
    rows.push_back(dim_line(std::format("{} windows | {} clients | {}",
                                        session->windows,
                                        attached_client_count(state, session->name),
                                        session->attached ? "attached" : "detached")));
    rows.push_back(ftxui::separator());
    rows.push_back(heading(state.theme, "windows"));

    if (state.windows().empty()) {
        rows.push_back(dim_line("  No windows loaded"));
    } else {
        for (const auto& window : state.windows()) {
            if (window.session != session->name) {
                continue;
            }
            const bool selected =
                state.selected_window().has_value() && window.id == *state.selected_window();
            auto line = ftxui::hbox({
                ftxui::text("  "),
                ftxui::text(window.active ? "* " : "  ") |
                    ftxui::color(ui::theme_color(state.theme.accent_info)),
                ftxui::text(window_label(window)) | ftxui::flex,
                ftxui::text(std::to_string(window.panes) + " panes") |
                    ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 10),
            });
            if (selected) {
                line = std::move(line) | ftxui::bold;
            }
            rows.push_back(std::move(line));
        }
    }

    if (const auto* window = selected_window(state); window != nullptr) {
        rows.push_back(ftxui::separator());
        rows.push_back(heading(state.theme, "panes in " + window_label(*window)));
        append_pane_rows(rows, panes_for_window(state, window->id), state.theme);
    }

    return ui::render_scrollable_rows(std::move(rows));
}

ftxui::Element render_window_overview(const AppState& state) {
    const auto* window = selected_window(state);
    if (window == nullptr) {
        return ftxui::text("No selected window") | ftxui::center;
    }

    ftxui::Elements rows;
    rows.push_back(heading(state.theme, window_label(*window)));
    rows.push_back(dim_line(std::format("{} | {} panes | {}",
                                        std::string{window->session.as_str()},
                                        window->panes,
                                        window->active ? "active" : "inactive")));
    rows.push_back(ftxui::separator());
    rows.push_back(heading(state.theme, "panes"));
    append_pane_rows(rows, panes_for_window(state, window->id), state.theme);
    return ui::render_scrollable_rows(std::move(rows));
}

struct SnapshotSession {
    std::string name;
    std::vector<std::string> windows;
};

SnapshotSession& find_or_add_session(std::vector<SnapshotSession>& sessions,
                                     std::string_view name) {
    const auto it = std::ranges::find_if(
        sessions, [&](const SnapshotSession& session) { return session.name == name; });
    if (it != sessions.end()) {
        return *it;
    }
    sessions.push_back(SnapshotSession{.name = std::string{name}, .windows = {}});
    return sessions.back();
}

std::vector<SnapshotSession> snapshot_sessions(const snapshots::Snapshot& snapshot) {
    std::vector<SnapshotSession> sessions;
    sessions.reserve(snapshot.session_names.size());
    for (const auto& name : snapshot.session_names) {
        (void)find_or_add_session(sessions, name);
    }
    for (const auto& [session_name, window_name] : snapshot.windows) {
        find_or_add_session(sessions, session_name).windows.push_back(window_name);
    }
    return sessions;
}

const snapshots::Snapshot* snapshot_by_path(const AppState& state,
                                            const std::filesystem::path& path) {
    const auto it = std::ranges::find_if(
        state.snapshots(), [&](const snapshots::Snapshot& row) { return row.path == path; });
    return it == state.snapshots().end() ? nullptr : &*it;
}

void append_snapshot_tree(ftxui::Elements& rows,
                          const snapshots::Snapshot& snapshot,
                          const config::Theme& theme) {
    const auto sessions = snapshot_sessions(snapshot);
    if (sessions.empty()) {
        rows.push_back(dim_line("  No sessions recorded"));
        return;
    }
    for (const auto& session : sessions) {
        rows.push_back(ftxui::hbox({
            ftxui::text("  "),
            ftxui::text("* ") | ftxui::color(ui::theme_color(theme.accent_info)),
            ftxui::text(session.name),
        }));
        if (session.windows.empty()) {
            rows.push_back(dim_line("      No windows recorded"));
            continue;
        }
        for (const auto& window : session.windows) {
            rows.push_back(ftxui::hbox({
                ftxui::text("      "),
                ftxui::text(window),
            }));
        }
    }
}

ftxui::Element render_snapshot_overview(const AppState& state, const std::filesystem::path& path) {
    const auto* snapshot = snapshot_by_path(state, path);
    if (snapshot == nullptr) {
        return ftxui::text("Selected snapshot is no longer available") | ftxui::center;
    }

    ftxui::Elements rows;
    rows.push_back(heading(state.theme, snapshot->timestamp.display()));
    rows.push_back(dim_line(snapshot->path.filename().string()));
    rows.push_back(dim_line(
        std::format("{} sessions | {} windows", snapshot->session_count, snapshot->window_count)));
    rows.push_back(ftxui::separator());
    rows.push_back(heading(state.theme, "sessions"));
    append_snapshot_tree(rows, *snapshot, state.theme);
    return ui::render_scrollable_rows(std::move(rows));
}

bool contains_string(const std::vector<std::string>& values, std::string_view value) {
    return std::ranges::any_of(values, [&](const std::string& row) { return row == value; });
}

ftxui::Element render_snapshot_date_overview(const AppState& state,
                                             const std::optional<std::string>& selected_date) {
    if (state.snapshots().empty()) {
        return ftxui::text("No snapshots") | ftxui::center;
    }

    const auto date = selected_date.value_or(date_label(state.snapshots().front().timestamp));
    std::vector<const snapshots::Snapshot*> group;
    std::vector<std::string> sessions;
    for (const auto& snapshot : state.snapshots()) {
        if (date_label(snapshot.timestamp) != date) {
            continue;
        }
        group.push_back(&snapshot);
        for (const auto& session : snapshot.session_names) {
            if (!contains_string(sessions, session)) {
                sessions.push_back(session);
            }
        }
    }

    if (group.empty()) {
        return ftxui::text("No snapshots for selected date") | ftxui::center;
    }

    const auto latest = std::ranges::max_element(
        group, {}, [](const snapshots::Snapshot* snapshot) { return snapshot->timestamp; });
    const auto* latest_snapshot = latest == group.end() ? group.front() : *latest;

    ftxui::Elements rows;
    rows.push_back(heading(state.theme, date));
    rows.push_back(dim_line(std::format(
        "{} snapshots | latest {}", group.size(), latest_snapshot->timestamp.display())));
    rows.push_back(ftxui::separator());
    rows.push_back(heading(state.theme, "sessions seen"));
    if (sessions.empty()) {
        rows.push_back(dim_line("  No sessions recorded"));
    } else {
        for (const auto& session : sessions) {
            rows.push_back(ftxui::hbox({
                ftxui::text("  "),
                ftxui::text("* ") | ftxui::color(ui::theme_color(state.theme.accent_info)),
                ftxui::text(session),
            }));
        }
    }
    rows.push_back(ftxui::separator());
    rows.push_back(heading(state.theme, "latest snapshot"));
    append_snapshot_tree(rows, *latest_snapshot, state.theme);
    return ui::render_scrollable_rows(std::move(rows));
}

}  // namespace

MainView::MainView(AppState& state,
                   tmux::CommandRunner runner,
                   tmux::RunConfig run_config,
                   MainViewConfig view_config)
    : state_(&state),
      runner_(std::move(runner)),
      run_config_(std::move(run_config)),
      view_config_(view_config) {}

Result<void> MainView::refresh() {
    if (!state_->selected_pane().has_value()) {
        state_->clear_refresh_error(kPanel);
        return {};
    }
    if (selected_is_current_pane()) {
        cache_.reset();
        state_->clear_refresh_error(kPanel);
        return {};
    }
    if (cache_valid()) {
        return {};
    }

    auto content = tmux::capture_pane(*state_->selected_pane(), runner_, run_config_);
    ++capture_count_;
    if (!content.has_value()) {
        if (content.error().kind() == ErrorKind::kPending) {
            return {};
        }
        auto error = std::move(content).error();
        state_->set_refresh_error(kPanel, error);
        return std::unexpected(std::move(error));
    }
    if (content->size() > view_config_.max_capture_bytes) {
        Error error{
            ErrorKind::kExternalCommandFailure,
            "captured pane output exceeded view limit of " +
                std::to_string(view_config_.max_capture_bytes) + " bytes",
        };
        state_->set_refresh_error(kPanel, error);
        return std::unexpected(std::move(error));
    }

    cache_ = CacheEntry{
        .pane = *state_->selected_pane(),
        .refresh_token = state_->capture_refresh_token(),
        .content = std::move(*content),
    };
    state_->clear_refresh_error(kPanel);
    return {};
}

ftxui::Element MainView::render(bool focused) const {
    return render(focused, MainViewContext{});
}

ftxui::Element MainView::render(bool focused, const MainViewContext& context) const {
    return ftxui::vbox({
        lazytmux::ui::render_panel_title(title(context), focused),
        ftxui::separator(),
        render_body(context) | ftxui::flex,
    });
}

ftxui::Element MainView::render_body() const {
    return render_body(MainViewContext{});
}

ftxui::Element MainView::render_body(const MainViewContext& context) const {
    if (state_->sessions().empty() && !state_->selected_pane().has_value() &&
        context.source != PanelKind::kSnapshots) {
        ftxui::Elements rows{
            ftxui::text("No sessions available") | ftxui::bold,
            ftxui::text("Press 2 for Sessions, then n to create a session."),
            ftxui::text("Creating a session starts the selected server if needed."),
            ftxui::text("Press r to retry, or q to quit."),
        };
        for (const auto panel : {PanelKind::kStatus, PanelKind::kSessions}) {
            if (const auto* error = state_->refresh_error(panel); error != nullptr) {
                rows.push_back(ftxui::paragraph(std::string{error->message()}) |
                               ftxui::color(ui::theme_color(state_->theme.accent_error)));
            }
        }
        return ftxui::vbox(std::move(rows)) | ftxui::center;
    }
    if (!is_capture_context(context)) {
        return render_contextual_content(context);
    }

    const auto* error = state_->refresh_error(kPanel);
    if (error == nullptr) {
        return render_content();
    }
    return ftxui::vbox({
        render_content() | ftxui::flex,
        lazytmux::ui::render_footer("", error),
    });
}

std::string MainView::title(const MainViewContext& context) const {
    switch (context.source) {
        case PanelKind::kStatus:
        case PanelKind::kSessions:
            return "Session Overview";
        case PanelKind::kWindows:
            return "Window Overview";
        case PanelKind::kSnapshots:
            if (context.snapshot_path.has_value()) {
                return "Snapshot Overview";
            }
            return "Snapshot Group";
        case PanelKind::kPanes:
        case PanelKind::kMain:
            return "Pane Capture";
        case PanelKind::kCount:
            return "Overview";
    }
    return "Overview";
}

std::uint32_t MainView::capture_count() const noexcept {
    return capture_count_;
}

bool MainView::cache_valid() const {
    return cache_.has_value() && state_->selected_pane().has_value() &&
           !selected_is_current_pane() && cache_->pane == *state_->selected_pane() &&
           cache_->refresh_token == state_->capture_refresh_token();
}

bool MainView::selected_is_current_pane() const {
    return view_config_.current_pane.has_value() && state_->selected_pane().has_value() &&
           *view_config_.current_pane == *state_->selected_pane();
}

ftxui::Element MainView::render_content() const {
    if (selected_is_current_pane()) {
        return ftxui::text("Current lazytmux pane") | ftxui::center;
    }
    if (!state_->selected_pane().has_value() && !cache_.has_value()) {
        return ftxui::text("No selected pane") | ftxui::center;
    }
    if (!cache_.has_value()) {
        return ftxui::text("No capture yet") | ftxui::center;
    }

    return ansi::render(cache_->content) | ftxui::frame;
}

ftxui::Element MainView::render_contextual_content(const MainViewContext& context) const {
    switch (context.source) {
        case PanelKind::kStatus:
        case PanelKind::kSessions:
            return render_session_overview(*state_);
        case PanelKind::kWindows:
            return render_window_overview(*state_);
        case PanelKind::kSnapshots:
            if (context.snapshot_path.has_value()) {
                return render_snapshot_overview(*state_, *context.snapshot_path);
            }
            return render_snapshot_date_overview(*state_, context.snapshot_date);
        case PanelKind::kPanes:
        case PanelKind::kMain:
            return render_content();
        case PanelKind::kCount:
            break;
    }
    return render_session_overview(*state_);
}

}  // namespace lazytmux::views
