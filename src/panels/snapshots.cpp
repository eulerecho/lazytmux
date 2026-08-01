#include <lazytmux/panels/snapshots.hpp>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <iterator>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lazytmux::panels {

namespace {

constexpr PanelKind kPanel = PanelKind::kSnapshots;
constexpr int kPageRows = 8;
constexpr std::string_view kDateRowPrefix = "date:";
constexpr std::string_view kSnapshotRowPrefix = "snapshot:";

enum class SnapshotRowKind {
    kDate,
    kSnapshot,
};

struct SnapshotRow {
    SnapshotRowKind kind{};
    std::string id;
    std::string date;
    const snapshots::Snapshot* snapshot{};
    snapshots::Timestamp timestamp{};
    std::size_t group_count{};
    bool expanded{};
};

bool is_filter_entry_key(const ui::Key& key) {
    return key == ui::Key::character('/') || key == ui::Key::character('f');
}

bool is_drill_key(const ui::Key& key) {
    return key == ui::Key::character('l') || key == ui::Key::named(ui::KeyCode::kArrowRight);
}

bool is_back_key(const ui::Key& key) {
    return key == ui::Key::character('h') || key == ui::Key::named(ui::KeyCode::kArrowLeft);
}

bool is_toggle_key(const ui::Key& key) {
    return key == ui::Key::character(' ');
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

std::string date_row_id(std::string_view date) {
    return std::string{kDateRowPrefix} + std::string{date};
}

std::string snapshot_row_id(const std::filesystem::path& path) {
    return std::string{kSnapshotRowPrefix} + path.string();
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

std::vector<SnapshotRow> visible_rows(
    std::span<const ui::FilteredItem<snapshots::Snapshot>> snapshots,
    const std::set<std::string>& collapsed_dates) {
    std::vector<SnapshotRow> rows;
    rows.reserve(snapshots.size() * 2U);
    for (std::size_t index = 0; index < snapshots.size(); ++index) {
        const auto& snapshot = *snapshots[index].item;
        const auto date = date_label(snapshot.timestamp);
        const bool new_group =
            index == 0U || date_label(snapshots[index - 1U].item->timestamp) != date;
        const bool expanded = !collapsed_dates.contains(date);
        if (new_group) {
            rows.push_back(SnapshotRow{
                .kind = SnapshotRowKind::kDate,
                .id = date_row_id(date),
                .date = date,
                .snapshot = nullptr,
                .timestamp = snapshot.timestamp,
                .group_count = group_size(snapshots, index),
                .expanded = expanded,
            });
        }
        if (!expanded) {
            continue;
        }
        rows.push_back(SnapshotRow{
            .kind = SnapshotRowKind::kSnapshot,
            .id = snapshot_row_id(snapshot.path),
            .date = date,
            .snapshot = &snapshot,
            .timestamp = snapshot.timestamp,
            .group_count = 0,
            .expanded = true,
        });
    }
    return rows;
}

ftxui::Element render_date_header(const SnapshotRow& row,
                                  bool selected,
                                  bool focused,
                                  const config::Theme& theme) {
    auto line = ftxui::hbox({
        ftxui::text(selected ? ">" : " ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
        ftxui::text(row.expanded ? "v " : "> ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
        ftxui::text(row.date + " ") | ftxui::bold,
        ftxui::text(count_label(row.group_count, "snapshot", "snapshots")) | ftxui::dim,
    });
    if (selected && focused) {
        line = std::move(line) | ftxui::bgcolor(ui::theme_color(theme.selected_bg));
    }
    if (selected) {
        line = std::move(line) | ftxui::focus;
    }
    return std::move(line) | ftxui::color(ui::theme_color(theme.header_text));
}

ftxui::Element render_snapshot_row(const snapshots::Snapshot& snapshot,
                                   bool selected,
                                   bool focused,
                                   const config::Theme& theme) {
    auto line = ftxui::hbox({
        ftxui::text(selected ? ">" : " ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 2),
        ftxui::text("  "),
        ftxui::text(snapshot_row_text(snapshot)) | ftxui::flex,
    });
    if (selected && focused) {
        line = std::move(line) | ftxui::bgcolor(ui::theme_color(theme.selected_bg));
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
        if (snapshots.error().kind() == ErrorKind::kPending) {
            return {};
        }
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
    if (is_drill_key(key)) {
        (void)drill_selection();
        return std::nullopt;
    }
    if (is_back_key(key)) {
        (void)back_selection();
        return std::nullopt;
    }
    if (is_toggle_key(key)) {
        (void)toggle_selected_group();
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
    const auto snapshot_rows = visible_rows(visible, collapsed_dates_);
    std::vector<ftxui::Element> rows;

    if (visible.empty()) {
        rows.push_back(
            ftxui::text(state_->snapshots().empty() ? "No snapshots" : "No matching snapshots") |
            ftxui::center);
    } else {
        rows.reserve(snapshot_rows.size());
        const auto selected = selection_.selected();
        for (const auto& row : snapshot_rows) {
            const bool selected_row = selected.has_value() && *selected == row.id;
            if (row.kind == SnapshotRowKind::kDate) {
                rows.push_back(render_date_header(row, selected_row, focused, state_->theme));
                continue;
            }
            rows.push_back(
                render_snapshot_row(*row.snapshot, selected_row, focused, state_->theme));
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

std::optional<std::filesystem::path> SnapshotsPanel::selected_snapshot() const {
    const auto selected = selection_.selected();
    if (!selected.has_value()) {
        return std::nullopt;
    }
    for (const auto& row : visible_rows(visible_snapshots(), collapsed_dates_)) {
        if (row.id == *selected && row.snapshot != nullptr) {
            return row.snapshot->path;
        }
    }
    return std::nullopt;
}

std::optional<std::string> SnapshotsPanel::selected_date() const {
    const auto selected = selection_.selected();
    if (!selected.has_value()) {
        return std::nullopt;
    }
    for (const auto& row : visible_rows(visible_snapshots(), collapsed_dates_)) {
        if (row.id == *selected) {
            return row.date;
        }
    }
    return std::nullopt;
}

std::uint64_t SnapshotsPanel::revision() const noexcept {
    return revision_;
}

bool SnapshotsPanel::move_selection(int delta, bool wrap) {
    const auto before = selection_.selected();
    const bool moved = selection_.page(delta, wrap);
    if (before != selection_.selected()) {
        ++revision_;
    }
    return moved;
}

bool SnapshotsPanel::jump_selection(bool last) {
    const auto before = selection_.selected();
    const bool moved = last ? selection_.end() : selection_.home();
    if (before != selection_.selected()) {
        ++revision_;
    }
    return moved;
}

bool SnapshotsPanel::drill_selection() {
    const auto selected = selection_.selected();
    if (!selected.has_value()) {
        return false;
    }

    const auto rows = visible_rows(visible_snapshots(), collapsed_dates_);
    const auto it =
        std::ranges::find_if(rows, [&](const SnapshotRow& row) { return row.id == *selected; });
    if (it == rows.end() || it->kind != SnapshotRowKind::kDate) {
        return false;
    }

    if (!it->expanded) {
        collapsed_dates_.erase(it->date);
        ++revision_;
        repair_selection();
        (void)select_row(it->id);
        return true;
    }

    for (auto child = std::next(it); child != rows.end(); ++child) {
        if (child->kind == SnapshotRowKind::kDate) {
            break;
        }
        if (child->kind == SnapshotRowKind::kSnapshot) {
            return select_row(child->id);
        }
    }
    return false;
}

bool SnapshotsPanel::back_selection() {
    const auto selected = selection_.selected();
    if (!selected.has_value()) {
        return false;
    }

    const auto rows = visible_rows(visible_snapshots(), collapsed_dates_);
    const auto it =
        std::ranges::find_if(rows, [&](const SnapshotRow& row) { return row.id == *selected; });
    if (it == rows.end()) {
        return false;
    }

    if (it->kind == SnapshotRowKind::kSnapshot) {
        return select_row(date_row_id(it->date));
    }
    if (it->expanded) {
        collapsed_dates_.insert(it->date);
        ++revision_;
        repair_selection();
        (void)select_row(it->id);
        return true;
    }
    return false;
}

bool SnapshotsPanel::toggle_selected_group() {
    const auto selected = selection_.selected();
    if (!selected.has_value()) {
        return false;
    }

    const auto rows = visible_rows(visible_snapshots(), collapsed_dates_);
    const auto it =
        std::ranges::find_if(rows, [&](const SnapshotRow& row) { return row.id == *selected; });
    if (it == rows.end() || it->kind != SnapshotRowKind::kDate) {
        return false;
    }
    if (it->expanded) {
        collapsed_dates_.insert(it->date);
    } else {
        collapsed_dates_.erase(it->date);
    }
    ++revision_;
    repair_selection();
    (void)select_row(it->id);
    return true;
}

bool SnapshotsPanel::select_row(const std::string& id) {
    const auto before = selection_.selected();
    const bool selected = selection_.select(id);
    if (selected && before != selection_.selected()) {
        ++revision_;
    }
    return selected;
}

void SnapshotsPanel::repair_selection() {
    std::vector<std::string> ids;
    const auto rows = visible_rows(visible_snapshots(), collapsed_dates_);
    ids.reserve(rows.size());
    for (const auto& row : rows) {
        ids.push_back(row.id);
    }

    const auto before = selection_.selected();
    selection_.replace(std::move(ids));
    if (before != selection_.selected()) {
        ++revision_;
    }
}

ftxui::Element SnapshotsPanel::render_footer() const {
    const auto restore = restore_status_text(state_->snapshot_restore());
    if (!restore.empty()) {
        return ftxui::text(restore) | ftxui::dim;
    }
    return ui::render_footer("", state_->refresh_error(kPanel), state_->theme);
}

}  // namespace lazytmux::panels
