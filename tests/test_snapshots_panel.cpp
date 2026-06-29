#include <lazytmux/panels/snapshots.hpp>

#include <filesystem>
#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lazytmux::panels {
namespace {

snapshots::Snapshot snapshot(std::filesystem::path path,
                             snapshots::Timestamp timestamp,
                             std::vector<std::string> sessions,
                             std::vector<std::pair<std::string, std::string>> windows) {
    return snapshots::Snapshot{
        .path = std::move(path),
        .timestamp = timestamp,
        .session_count = static_cast<std::uint32_t>(sessions.size()),
        .window_count = static_cast<std::uint32_t>(windows.size()),
        .session_names = std::move(sessions),
        .windows = std::move(windows),
    };
}

snapshots::Timestamp ts(std::uint8_t day) {
    return snapshots::Timestamp{
        .year = 2026,
        .month = 5,
        .day = day,
        .hour = 12,
        .minute = 0,
        .second = 0,
    };
}

snapshots::Timestamp ts_at(std::uint8_t day,
                           std::uint8_t hour,
                           std::uint8_t minute,
                           std::uint8_t second) {
    return snapshots::Timestamp{
        .year = 2026,
        .month = 5,
        .day = day,
        .hour = hour,
        .minute = minute,
        .second = second,
    };
}

std::string render_to_string(ftxui::Element element, int width = 100, int height = 30) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, std::move(element));
    return screen.ToString();
}

TEST(SnapshotsPanelTest, RefreshPreservesNewestFirstOrderFromLister) {
    AppState state;
    SnapshotsPanel panel{state, [] {
                             return Result<std::vector<snapshots::Snapshot>>{{
                                 snapshot("/tmp/new.txt", ts(3), {"dev"}, {{"dev", "editor"}}),
                                 snapshot("/tmp/old.txt", ts(1), {"ops"}, {{"ops", "shell"}}),
                             }};
                         }};

    auto result = panel.refresh();

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_EQ(state.snapshots().size(), 2U);
    EXPECT_EQ(state.snapshots()[0].path.filename(), "new.txt");
    EXPECT_FALSE(panel.selected_snapshot().has_value());

    (void)panel.handle_key(ui::Key::character('l'));

    ASSERT_TRUE(panel.selected_snapshot().has_value());
    EXPECT_EQ(panel.selected_snapshot()->filename(), "new.txt");
}

TEST(SnapshotsPanelTest, RefreshFailurePreservesOldDataAndStoresError) {
    AppState state;
    state.replace_snapshots({snapshot("/tmp/old.txt", ts(1), {"dev"}, {{"dev", "editor"}})});
    SnapshotsPanel panel{state, [] {
                             return Result<std::vector<snapshots::Snapshot>>{
                                 std::unexpected(Error{ErrorKind::kIo, "snapshot scan failed"})};
                         }};

    auto result = panel.refresh();

    EXPECT_FALSE(result.has_value());
    ASSERT_EQ(state.snapshots().size(), 1U);
    EXPECT_EQ(state.snapshots()[0].path.filename(), "old.txt");
    const auto* error = state.refresh_error(PanelKind::kSnapshots);
    ASSERT_NE(error, nullptr);
    EXPECT_NE(error->message().find("snapshot scan failed"), std::string_view::npos);
}

TEST(SnapshotsPanelTest, RestoreInProgressAndResultRenderInFooter) {
    AppState state;
    SnapshotsPanel panel{state};
    state.begin_snapshot_restore("/tmp/new.txt");

    auto rendered = render_to_string(panel.render(true));
    EXPECT_NE(rendered.find("restore: running"), std::string::npos);

    state.finish_snapshot_restore({});
    rendered = render_to_string(panel.render(true));
    EXPECT_NE(rendered.find("restore: Restore complete"), std::string::npos);
}

TEST(SnapshotsPanelTest, FilterMatchesSessionAndWindowText) {
    AppState state;
    state.replace_snapshots({
        snapshot("/tmp/dev.txt", ts(3), {"dev"}, {{"dev", "editor"}}),
        snapshot("/tmp/ops.txt", ts(2), {"ops"}, {{"ops", "logs"}}),
    });
    state.filter(PanelKind::kSnapshots).enter();
    ASSERT_TRUE(state.filter(PanelKind::kSnapshots).handle_key(KeyEvent{.ch = 'l'}));
    SnapshotsPanel panel{state};

    const auto rendered = render_to_string(panel.render(true));

    EXPECT_EQ(rendered.find("dev.txt"), std::string::npos);
    EXPECT_NE(rendered.find("ops.txt"), std::string::npos);
}

TEST(SnapshotsPanelTest, NavigationUpdatesLocalSelection) {
    AppState state;
    state.replace_snapshots({
        snapshot("/tmp/new.txt", ts(3), {"dev"}, {{"dev", "editor"}}),
        snapshot("/tmp/old.txt", ts(1), {"ops"}, {{"ops", "shell"}}),
    });
    SnapshotsPanel panel{state};

    (void)panel.handle_key(ui::Key::named(ui::KeyCode::kArrowDown));

    ASSERT_TRUE(panel.selected_snapshot().has_value());
    EXPECT_EQ(panel.selected_snapshot()->filename(), "new.txt");

    (void)panel.handle_key(ui::Key::named(ui::KeyCode::kArrowDown));
    EXPECT_FALSE(panel.selected_snapshot().has_value());

    (void)panel.handle_key(ui::Key::named(ui::KeyCode::kArrowDown));
    ASSERT_TRUE(panel.selected_snapshot().has_value());
    EXPECT_EQ(panel.selected_snapshot()->filename(), "old.txt");
}

TEST(SnapshotsPanelTest, RenderGroupsSnapshotsByDateAndShowsSessionWindows) {
    AppState state;
    state.replace_snapshots({
        snapshot("/tmp/tmux_resurrect_20260503T120000.txt",
                 ts_at(3, 12, 0, 0),
                 {"dev", "ops"},
                 {{"dev", "editor"}, {"dev", "logs"}, {"ops", "shell"}}),
        snapshot("/tmp/tmux_resurrect_20260503T114500.txt",
                 ts_at(3, 11, 45, 0),
                 {"dev"},
                 {{"dev", "codex"}}),
        snapshot("/tmp/tmux_resurrect_20260502T210000.txt",
                 ts_at(2, 21, 0, 0),
                 {"notes"},
                 {{"notes", "scratch"}}),
    });
    SnapshotsPanel panel{state};

    const auto rendered = render_to_string(panel.render_body(true), 140, 12);

    EXPECT_NE(rendered.find("2026-05-03"), std::string::npos);
    EXPECT_NE(rendered.find("2 snapshots"), std::string::npos);
    EXPECT_NE(rendered.find("12:00:00"), std::string::npos);
    EXPECT_NE(rendered.find("2s/3w dev: editor,logs; ops: shell"), std::string::npos);
    EXPECT_NE(rendered.find("2026-05-02"), std::string::npos);
    EXPECT_NE(rendered.find("1 snapshot"), std::string::npos);
}

TEST(SnapshotsPanelTest, DateHeadersDrillBackAndFold) {
    AppState state;
    state.replace_snapshots({
        snapshot("/tmp/tmux_resurrect_20260503T120000.txt",
                 ts_at(3, 12, 0, 0),
                 {"dev"},
                 {{"dev", "editor"}}),
        snapshot("/tmp/tmux_resurrect_20260503T114500.txt",
                 ts_at(3, 11, 45, 0),
                 {"dev"},
                 {{"dev", "codex"}}),
    });
    SnapshotsPanel panel{state};

    EXPECT_FALSE(panel.selected_snapshot().has_value());

    (void)panel.handle_key(ui::Key::character('l'));
    ASSERT_TRUE(panel.selected_snapshot().has_value());
    EXPECT_EQ(panel.selected_snapshot()->filename(), "tmux_resurrect_20260503T120000.txt");

    (void)panel.handle_key(ui::Key::character('h'));
    EXPECT_FALSE(panel.selected_snapshot().has_value());

    (void)panel.handle_key(ui::Key::character('h'));
    auto rendered = render_to_string(panel.render_body(true), 120, 8);
    EXPECT_NE(rendered.find("2026-05-03"), std::string::npos);
    EXPECT_NE(rendered.find("2 snapshots"), std::string::npos);
    EXPECT_EQ(rendered.find("12:00:00"), std::string::npos);
    EXPECT_EQ(rendered.find("11:45:00"), std::string::npos);

    (void)panel.handle_key(ui::Key::character('l'));
    rendered = render_to_string(panel.render_body(true), 120, 8);
    EXPECT_NE(rendered.find("12:00:00"), std::string::npos);
    EXPECT_NE(rendered.find("11:45:00"), std::string::npos);
}

TEST(SnapshotsPanelTest, RenderScrollsSelectedSnapshotIntoView) {
    AppState state;
    std::vector<snapshots::Snapshot> snapshots;
    snapshots.reserve(32);
    for (int index = 0; index < 32; ++index) {
        snapshots.push_back(snapshot(
            "/tmp/snapshot" + std::to_string(index) + ".txt", ts(3), {"dev"}, {{"dev", "editor"}}));
    }
    state.replace_snapshots(std::move(snapshots));
    SnapshotsPanel panel{state};

    for (int index = 0; index < 21; ++index) {
        (void)panel.handle_key(ui::Key::named(ui::KeyCode::kArrowDown));
    }
    const auto rendered = render_to_string(panel.render_body(true), 80, 6);

    EXPECT_NE(rendered.find("snapshot20.txt"), std::string::npos);
    EXPECT_EQ(rendered.find("snapshot0.txt"), std::string::npos);
}

}  // namespace
}  // namespace lazytmux::panels
