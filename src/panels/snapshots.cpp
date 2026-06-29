#include <lazytmux/panels/snapshots.hpp>

#include <algorithm>
#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lazytmux::panels {

namespace {

constexpr PanelKind kPanel = PanelKind::kSnapshots;
constexpr int kPageRows = 8;

bool is_filter_entry_key(const ui::Key& key) {
    return key == ui::Key::character('/') || key == ui::Key::character('f');
}

std::string snapshot_filter_text(const snapshots::Snapshot& snapshot) {
    std::string out = snapshot.path.filename().string();
    for (const auto& session : snapshot.session_names) {
        out += " ";
        out += session;
    }
    for (const auto& [session, window] : snapshot.windows) {
        out += " ";
        out += session;
        out += " ";
        out += window;
    }
    return out;
}

std::string date_label(const snapshots::Timestamp& timestamp) {
    return std::format("{:04d}-{:02d}-{:02d}", timestamp.year, timestamp.month, timestamp.day);
}

std::string time_label(const snapshots::Timestamp& timestamp) {
    return std::format("{:02d}:{:02d}:{:02d}", timestamp.hour, timestamp.minute, timestamp.second);
}

std::string count_label(std::size_t count, std::string_view singular, std::string_view plural) {
    return std::format("{} {}", count, count == 1U ? singular : plural);
}

struct SessionDetail {
    std::string name;
    std::vector<std::string> windows;
};

SessionDetail& find_or_add_session(std::vector<SessionDetail>& details, std::string_view name) {
    const auto it = std::ranges::find_if(
        details, [&](const SessionDetail& detail) { return detail.name == name; });
    if (it != details.end()) {
        return *it;
    }
    details.push_back(SessionDetail{.name = std::string{name}, .windows = {}});
    return details.back();
}

std::string session_window_summary(const snapshots::Snapshot& snapshot) {
    std::vector<SessionDetail> details;
    details.reserve(snapshot.session_names.size());
    for (const auto& session : snapshot.session_names) {
        (void)find_or_add_session(details, session);
    }
    for (const auto& [session, window] : snapshot.windows) {
        find_or_add_session(details, session).windows.push_back(window);
    }

    std::string out = std::format("{}s/{}w", snapshot.session_count, snapshot.window_count);
    for (std::size_t index = 0; index < details.size(); ++index) {
        const auto& detail = details[index];
        out += index == 0U ? " " : "; ";
        out += detail.name;
        if (detail.windows.empty()) {
            continue;
        }
        out += ": ";
        for (std::size_t window_index = 0; window_index < detail.windows.size(); ++window_index) {
            if (window_index != 0U) {
                out += ",";
            }
            out += detail.windows[window_index];
        }
    }
    return out;
}

std::string snapshot_row_text(const snapshots::Snapshot& snapshot) {
    return time_label(snapshot.timestamp) + "  " + session_window_summary(snapshot) + "  " +
           snapshot.path.filename().string();
}

std::size_t group_size(std::span<const ui::FilteredItem<snapshots::Snapshot>> rows,
                       std::size_t first) {
    const auto date = date_label(rows[first].item->timestamp);
    std::size_t count = 0;
    for (std::size_t index = first; index < rows.size(); ++index) {
        if (date_label(rows[index].item->timestamp) != date) {
            break;
        }
        ++count;
    }
    return count;
}

ftxui::Element render_date_header(const snapshots::Timestamp& timestamp, std::size_t count) {
    return ftxui::hbox({
               ftxui::text("v ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
               ftxui::text(date_label(timestamp) + " ") | ftxui::bold,
               ftxui::text(count_label(count, "snapshot", "snapshots")) | ftxui::dim,
           }) |
           ftxui::color(ftxui::Color::GreenLight);
}

ftxui::Element render_snapshot_row(const snapshots::Snapshot& snapshot,
                                   bool selected,
                                   bool focused) {
    auto line = ftxui::hbox({
        ftxui::text(selected ? ">" : " ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
        ftxui::text("  "),
        ftxui::text(snapshot_row_text(snapshot)) | ftxui::flex,
    });
    if (selected && focused) {
        line = std::move(line) | ftxui::inverted;
    }
    if (selected) {
        line = std::move(line) | ftxui::focus;
    }
    return line;
}

std::string restore_status_text(const SnapshotRestoreState& state) {
    switch (state.status) {
        case SnapshotRestoreStatus::kIdle:
            return "";
        case SnapshotRestoreStatus::kRunning:
            return "restore: running";
        case SnapshotRestoreStatus::kSucceeded:
            return "restore: " + state.message;
        case SnapshotRestoreStatus::kFailed:
            return "restore failed: " + state.message;
    }
    return "";
}

}  // namespace

SnapshotsPanel::SnapshotsPanel(AppState& state, SnapshotLister lister)
    : state_(&state), lister_(std::move(lister)) {
    repair_selection();
}

Result<void> SnapshotsPanel::refresh() {
    auto snapshots = lister_();
    if (!snapshots.has_value()) {
        auto error = std::move(snapshots).error();
        state_->set_refresh_error(kPanel, error);
        return std::unexpected(std::move(error));
    }

    state_->replace_snapshots(std::move(*snapshots));
    repair_selection();
    state_->clear_refresh_error(kPanel);
    return {};
}

std::optional<ui::Action> SnapshotsPanel::handle_key(const ui::Key& key) {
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

ftxui::Element SnapshotsPanel::render(bool focused) const {
    return ftxui::vbox({
        ui::render_panel_title("Snapshots", focused),
        render_body(focused) | ftxui::flex,
    });
}

ftxui::Element SnapshotsPanel::render_body(bool focused) const {
    const auto visible = visible_snapshots();
    std::vector<ftxui::Element> rows;

    if (visible.empty()) {
        rows.push_back(
            ftxui::text(state_->snapshots().empty() ? "No snapshots" : "No matching snapshots") |
            ftxui::center);
    } else {
        rows.reserve(visible.size());
        for (std::size_t index = 0; index < visible.size(); ++index) {
            const auto& row = visible[index];
            const auto& snapshot = *row.item;
            if (index == 0U ||
                date_label(visible[index - 1U].item->timestamp) != date_label(snapshot.timestamp)) {
                rows.push_back(render_date_header(snapshot.timestamp, group_size(visible, index)));
            }
            const bool selected =
                selected_snapshot().has_value() && *selected_snapshot() == snapshot.path;
            rows.push_back(render_snapshot_row(snapshot, selected, focused));
        }
    }

    std::vector<ftxui::Element> elements;
    if (state_->filter(kPanel).is_active() || !state_->filter(kPanel).buffer().empty()) {
        elements.push_back(ftxui::text("filter: " + std::string{state_->filter(kPanel).buffer()}) |
                           ftxui::dim);
    }
    elements.push_back(ui::render_scrollable_rows(std::move(rows)));
    if (state_->refresh_error(kPanel) != nullptr ||
        state_->snapshot_restore().status != SnapshotRestoreStatus::kIdle) {
        elements.push_back(render_footer());
    }
    return ftxui::vbox(std::move(elements));
}

std::vector<ui::FilteredItem<snapshots::Snapshot>> SnapshotsPanel::visible_snapshots() const {
    return ui::filtered_items<snapshots::Snapshot>(
        state_->snapshots(), state_->filter(kPanel), [](const snapshots::Snapshot& snapshot) {
            return snapshot_filter_text(snapshot);
        });
}

const std::optional<std::filesystem::path>& SnapshotsPanel::selected_snapshot() const noexcept {
    return selection_.selected();
}

bool SnapshotsPanel::move_selection(int delta, bool wrap) {
    const auto visible = visible_snapshots();
    if (visible.empty()) {
        return false;
    }

    auto index = 0;
    if (selected_snapshot().has_value()) {
        const auto it = std::ranges::find_if(
            visible, [&](const auto& row) { return row.item->path == *selected_snapshot(); });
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
    return selection_.select(visible[static_cast<std::size_t>(next)].item->path);
}

bool SnapshotsPanel::jump_selection(bool last) {
    const auto visible = visible_snapshots();
    if (visible.empty()) {
        return false;
    }
    const auto& row = last ? visible.back() : visible.front();
    return selection_.select(row.item->path);
}

void SnapshotsPanel::repair_selection() {
    std::vector<std::filesystem::path> paths;
    const auto visible = visible_snapshots();
    paths.reserve(visible.size());
    for (const auto& row : visible) {
        paths.push_back(row.item->path);
    }
    selection_.replace(std::move(paths));
}

ftxui::Element SnapshotsPanel::render_footer() const {
    const auto restore = restore_status_text(state_->snapshot_restore());
    if (!restore.empty()) {
        return ftxui::text(restore) | ftxui::dim;
    }
    return ui::render_footer("", state_->refresh_error(kPanel));
}

}  // namespace lazytmux::panels
