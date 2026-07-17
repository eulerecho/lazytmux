#pragma once

#include <lazytmux/config.hpp>
#include <lazytmux/error.hpp>
#include <lazytmux/filter.hpp>
#include <lazytmux/snapshots/list.hpp>
#include <lazytmux/tmux/types.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/// @file
/// @brief UI-owned application state for the TUI panels.

namespace lazytmux {

enum class PanelKind : std::uint8_t {
    kStatus,
    kSessions,
    kWindows,
    kPanes,
    kSnapshots,
    kMain,
    kCount,
};

[[nodiscard]] std::string_view panel_kind_name(PanelKind kind) noexcept;

enum class SnapshotRestoreStatus {
    kIdle,
    kRunning,
    kSucceeded,
    kFailed,
};

struct SnapshotRestoreState {
    SnapshotRestoreStatus status{SnapshotRestoreStatus::kIdle};
    std::optional<std::filesystem::path> snapshot_path;
    std::string message;

    bool operator==(const SnapshotRestoreState&) const = default;
};

class AppState {
public:
    /// @brief Palette shared by all panels and contextual views.
    config::Theme theme{};
    [[nodiscard]] const std::vector<tmux::Session>& sessions() const noexcept;
    [[nodiscard]] const std::vector<tmux::Window>& windows() const noexcept;
    [[nodiscard]] const std::vector<tmux::Pane>& panes() const noexcept;
    [[nodiscard]] const std::vector<tmux::Client>& clients() const noexcept;
    [[nodiscard]] const std::vector<snapshots::Snapshot>& snapshots() const noexcept;

    [[nodiscard]] const std::optional<tmux::SessionName>& selected_session() const noexcept;
    [[nodiscard]] const std::optional<tmux::WindowId>& selected_window() const noexcept;
    [[nodiscard]] const std::optional<tmux::PaneId>& selected_pane() const noexcept;
    [[nodiscard]] const std::optional<tmux::ServerInfo>& server_info() const noexcept;

    void replace_sessions(std::vector<tmux::Session> sessions);
    void replace_windows(std::vector<tmux::Window> windows);
    void replace_panes(std::vector<tmux::Pane> panes);
    void replace_clients(std::vector<tmux::Client> clients);
    void replace_snapshots(std::vector<snapshots::Snapshot> snapshots);
    void set_server_info(tmux::ServerInfo info);
    void clear_server_info();

    [[nodiscard]] bool select_session(const tmux::SessionName& name);
    [[nodiscard]] bool select_window(const tmux::WindowId& id);
    [[nodiscard]] bool select_pane(const tmux::PaneId& id);
    /// @brief Clear a panel selection and its dependent selections when no rows match.
    void clear_selection(PanelKind panel);

    [[nodiscard]] FilterState& filter(PanelKind panel) noexcept;
    [[nodiscard]] const FilterState& filter(PanelKind panel) const noexcept;

    void set_refresh_error(PanelKind panel, Error error);
    void clear_refresh_error(PanelKind panel) noexcept;
    [[nodiscard]] const Error* refresh_error(PanelKind panel) const noexcept;

    void begin_snapshot_restore(std::filesystem::path snapshot_path);
    void finish_snapshot_restore(Result<void> result);
    [[nodiscard]] const SnapshotRestoreState& snapshot_restore() const noexcept;
    [[nodiscard]] std::optional<Result<void>> take_snapshot_restore_completion();

    void bump_capture_refresh_token() noexcept;
    [[nodiscard]] std::uint64_t capture_refresh_token() const noexcept;

private:
    [[nodiscard]] static std::size_t panel_index(PanelKind panel) noexcept;

    std::vector<tmux::Session> sessions_;
    std::vector<tmux::Window> windows_;
    std::vector<tmux::Pane> panes_;
    std::vector<tmux::Client> clients_;
    std::vector<snapshots::Snapshot> snapshots_;

    std::optional<tmux::SessionName> selected_session_;
    std::optional<tmux::WindowId> selected_window_;
    std::optional<tmux::PaneId> selected_pane_;
    std::optional<tmux::ServerInfo> server_info_;

    std::array<FilterState, static_cast<std::size_t>(PanelKind::kCount)> filters_{};
    std::array<std::optional<Error>, static_cast<std::size_t>(PanelKind::kCount)> refresh_errors_{};

    SnapshotRestoreState snapshot_restore_;
    std::optional<Result<void>> snapshot_restore_completion_;
    std::uint64_t capture_refresh_token_{};
};

}  // namespace lazytmux
