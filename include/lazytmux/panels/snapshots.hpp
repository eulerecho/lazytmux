#pragma once

#include <lazytmux/app_state.hpp>
#include <lazytmux/error.hpp>
#include <lazytmux/snapshots/list.hpp>
#include <lazytmux/ui/action.hpp>
#include <lazytmux/ui/keybinds.hpp>
#include <lazytmux/ui/panel.hpp>

#include <cstdint>
#include <filesystem>
#include <ftxui/dom/elements.hpp>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

/// @file
/// @brief Tmux-resurrect snapshot list panel.

namespace lazytmux::panels {

using SnapshotLister = std::function<Result<std::vector<snapshots::Snapshot>>()>;

class SnapshotsPanel {
public:
    explicit SnapshotsPanel(AppState& state, SnapshotLister lister = snapshots::list_snapshots);

    [[nodiscard]] Result<void> refresh();
    [[nodiscard]] std::optional<ui::Action> handle_key(const ui::Key& key);
    [[nodiscard]] ftxui::Element render(bool focused) const;
    [[nodiscard]] ftxui::Element render_body(bool focused) const;
    [[nodiscard]] std::vector<ui::FilteredItem<snapshots::Snapshot>> visible_snapshots() const;
    [[nodiscard]] std::optional<std::filesystem::path> selected_snapshot() const;
    [[nodiscard]] std::optional<std::string> selected_date() const;
    [[nodiscard]] std::uint64_t revision() const noexcept;

private:
    [[nodiscard]] bool move_selection(int delta, bool wrap);
    [[nodiscard]] bool jump_selection(bool last);
    [[nodiscard]] bool drill_selection();
    [[nodiscard]] bool back_selection();
    [[nodiscard]] bool toggle_selected_group();
    [[nodiscard]] bool select_row(const std::string& id);
    void repair_selection();
    [[nodiscard]] ftxui::Element render_footer() const;

    AppState* state_;
    SnapshotLister lister_;
    ui::SelectionModel<std::string> selection_;
    std::set<std::string> collapsed_dates_;
    std::uint64_t revision_{};
};

}  // namespace lazytmux::panels
