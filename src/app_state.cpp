#include <lazytmux/app_state.hpp>

#include <algorithm>
#include <utility>

namespace lazytmux {

namespace {

template <typename TValue, typename TId, typename TProjection>
std::optional<TId> repair_selection(const std::optional<TId>& current,
                                    const std::vector<TValue>& values,
                                    TProjection project) {
    if (current.has_value() && std::ranges::any_of(values, [&](const TValue& value) {
            return project(value) == *current;
        })) {
        return current;
    }
    if (values.empty()) {
        return std::nullopt;
    }
    return project(values.front());
}

}  // namespace

std::string_view panel_kind_name(PanelKind kind) noexcept {
    switch (kind) {
        case PanelKind::kStatus:
            return "status";
        case PanelKind::kSessions:
            return "sessions";
        case PanelKind::kWindows:
            return "windows";
        case PanelKind::kPanes:
            return "panes";
        case PanelKind::kSnapshots:
            return "snapshots";
        case PanelKind::kMain:
            return "main";
        case PanelKind::kCount:
            return "unknown";
    }
    return "unknown";
}

const std::vector<tmux::Session>& AppState::sessions() const noexcept {
    return sessions_;
}

const std::vector<tmux::Window>& AppState::windows() const noexcept {
    return windows_;
}

const std::vector<tmux::Pane>& AppState::panes() const noexcept {
    return panes_;
}

const std::vector<tmux::Client>& AppState::clients() const noexcept {
    return clients_;
}

const std::vector<snapshots::Snapshot>& AppState::snapshots() const noexcept {
    return snapshots_;
}

const std::optional<tmux::SessionName>& AppState::selected_session() const noexcept {
    return selected_session_;
}

const std::optional<tmux::WindowId>& AppState::selected_window() const noexcept {
    return selected_window_;
}

const std::optional<tmux::PaneId>& AppState::selected_pane() const noexcept {
    return selected_pane_;
}

const std::optional<tmux::ServerInfo>& AppState::server_info() const noexcept {
    return server_info_;
}

void AppState::replace_sessions(std::vector<tmux::Session> sessions) {
    sessions_ = std::move(sessions);
    const auto previous = selected_session_;
    selected_session_ = repair_selection(
        selected_session_, sessions_, [](const tmux::Session& session) { return session.name; });
    if (previous != selected_session_) {
        selected_window_.reset();
        selected_pane_.reset();
    }
}

void AppState::replace_windows(std::vector<tmux::Window> windows) {
    windows_ = std::move(windows);
    const auto previous = selected_window_;
    selected_window_ = repair_selection(
        selected_window_, windows_, [](const tmux::Window& window) { return window.id; });
    if (previous != selected_window_) {
        selected_pane_.reset();
    }
}

void AppState::replace_panes(std::vector<tmux::Pane> panes) {
    panes_ = std::move(panes);
    selected_pane_ =
        repair_selection(selected_pane_, panes_, [](const tmux::Pane& pane) { return pane.id; });
}

void AppState::replace_clients(std::vector<tmux::Client> clients) {
    clients_ = std::move(clients);
}

void AppState::replace_snapshots(std::vector<snapshots::Snapshot> snapshots) {
    snapshots_ = std::move(snapshots);
}

void AppState::set_server_info(tmux::ServerInfo info) {
    server_info_ = info;
}

void AppState::clear_server_info() {
    server_info_.reset();
}

bool AppState::select_session(const tmux::SessionName& name) {
    if (!std::ranges::any_of(sessions_,
                             [&](const tmux::Session& session) { return session.name == name; })) {
        return false;
    }
    if (!selected_session_.has_value() || *selected_session_ != name) {
        selected_window_.reset();
        selected_pane_.reset();
    }
    selected_session_ = name;
    return true;
}

bool AppState::select_window(const tmux::WindowId& id) {
    if (!std::ranges::any_of(windows_,
                             [&](const tmux::Window& window) { return window.id == id; })) {
        return false;
    }
    if (!selected_window_.has_value() || *selected_window_ != id) {
        selected_pane_.reset();
    }
    selected_window_ = id;
    return true;
}

bool AppState::select_pane(const tmux::PaneId& id) {
    if (!std::ranges::any_of(panes_, [&](const tmux::Pane& pane) { return pane.id == id; })) {
        return false;
    }
    selected_pane_ = id;
    return true;
}

FilterState& AppState::filter(PanelKind panel) noexcept {
    return filters_[panel_index(panel)];
}

void AppState::clear_selection(PanelKind panel) {
    if (panel == PanelKind::kSessions) {
        selected_session_.reset();
    }
    if (panel == PanelKind::kSessions || panel == PanelKind::kWindows) {
        selected_window_.reset();
    }
    if (panel == PanelKind::kSessions || panel == PanelKind::kWindows ||
        panel == PanelKind::kPanes) {
        selected_pane_.reset();
    }
}

const FilterState& AppState::filter(PanelKind panel) const noexcept {
    return filters_[panel_index(panel)];
}

void AppState::set_refresh_error(PanelKind panel, Error error) {
    refresh_errors_[panel_index(panel)] = std::move(error);
}

void AppState::clear_refresh_error(PanelKind panel) noexcept {
    refresh_errors_[panel_index(panel)].reset();
}

const Error* AppState::refresh_error(PanelKind panel) const noexcept {
    const auto& error = refresh_errors_[panel_index(panel)];
    if (!error.has_value()) {
        return nullptr;
    }
    return &*error;
}

void AppState::begin_snapshot_restore(std::filesystem::path snapshot_path) {
    snapshot_restore_ = SnapshotRestoreState{
        .status = SnapshotRestoreStatus::kRunning,
        .snapshot_path = std::move(snapshot_path),
        .message = "Restore running",
    };
    snapshot_restore_completion_.reset();
}

void AppState::finish_snapshot_restore(Result<void> result) {
    if (result.has_value()) {
        snapshot_restore_.status = SnapshotRestoreStatus::kSucceeded;
        snapshot_restore_.message = "Restore complete";
    } else {
        snapshot_restore_.status = SnapshotRestoreStatus::kFailed;
        snapshot_restore_.message = std::string{result.error().message()};
    }
    snapshot_restore_completion_ = std::move(result);
}

const SnapshotRestoreState& AppState::snapshot_restore() const noexcept {
    return snapshot_restore_;
}

std::optional<Result<void>> AppState::take_snapshot_restore_completion() {
    auto result = std::move(snapshot_restore_completion_);
    snapshot_restore_completion_.reset();
    return result;
}

void AppState::bump_capture_refresh_token() noexcept {
    ++capture_refresh_token_;
}

std::uint64_t AppState::capture_refresh_token() const noexcept {
    return capture_refresh_token_;
}

std::size_t AppState::panel_index(PanelKind panel) noexcept {
    const auto index = static_cast<std::size_t>(panel);
    const auto count = static_cast<std::size_t>(PanelKind::kCount);
    return index < count ? index : count - 1U;
}

}  // namespace lazytmux
