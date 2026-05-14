#include <lazytmux/app_state.hpp>

#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lazytmux {
namespace {

tmux::Session session(std::string name, std::string id) {
    return tmux::Session{
        .id = tmux::SessionId::from_validated(std::move(id)),
        .name = tmux::SessionName::from_validated(std::move(name)),
        .windows = 1,
        .attached = false,
        .last_activity_unix = 100,
    };
}

tmux::Window window(std::string id, std::string session_name = "dev") {
    return tmux::Window{
        .session = tmux::SessionName::from_validated(std::move(session_name)),
        .index = 0,
        .id = tmux::WindowId::from_validated(std::move(id)),
        .name = "editor",
        .active = false,
        .panes = 1,
    };
}

tmux::Pane pane(std::string id, std::string window_id = "@1") {
    return tmux::Pane{
        .window_id = tmux::WindowId::from_validated(std::move(window_id)),
        .index = 0,
        .id = tmux::PaneId::from_validated(std::move(id)),
        .command = "nvim",
        .current_path = "/home/pratik/work",
        .active = false,
    };
}

TEST(AppStateTest, SessionSelectionSurvivesRefreshWhenNameStillExists) {
    AppState state;
    state.replace_sessions({session("dev", "$1"), session("ops", "$2")});
    ASSERT_TRUE(state.select_session(tmux::SessionName::from_validated("ops")));

    state.replace_sessions({session("notes", "$3"), session("ops", "$2")});

    ASSERT_TRUE(state.selected_session().has_value());
    EXPECT_EQ(state.selected_session()->as_str(), "ops");
}

TEST(AppStateTest, MissingSelectionFallsBackDeterministicallyAndClearsCascade) {
    AppState state;
    state.replace_sessions({session("dev", "$1"), session("ops", "$2")});
    state.replace_windows({window("@1"), window("@2")});
    state.replace_panes({pane("%1"), pane("%2")});
    ASSERT_TRUE(state.select_session(tmux::SessionName::from_validated("ops")));
    ASSERT_TRUE(state.select_window(tmux::WindowId::from_validated("@2")));
    ASSERT_TRUE(state.select_pane(tmux::PaneId::from_validated("%2")));

    state.replace_sessions({session("notes", "$3"), session("dev", "$1")});

    ASSERT_TRUE(state.selected_session().has_value());
    EXPECT_EQ(state.selected_session()->as_str(), "notes");
    EXPECT_FALSE(state.selected_window().has_value());
    EXPECT_FALSE(state.selected_pane().has_value());
}

TEST(AppStateTest, WindowAndPaneSelectionRepairUsesFirstAvailableItem) {
    AppState state;
    state.replace_windows({window("@1"), window("@2")});
    state.replace_panes({pane("%1", "@1"), pane("%2", "@2")});
    ASSERT_TRUE(state.select_window(tmux::WindowId::from_validated("@2")));
    ASSERT_TRUE(state.select_pane(tmux::PaneId::from_validated("%2")));

    state.replace_windows({window("@3"), window("@4")});
    state.replace_panes({pane("%3", "@3")});

    ASSERT_TRUE(state.selected_window().has_value());
    EXPECT_EQ(state.selected_window()->as_str(), "@3");
    ASSERT_TRUE(state.selected_pane().has_value());
    EXPECT_EQ(state.selected_pane()->as_str(), "%3");
}

TEST(AppStateTest, RefreshErrorStoresAndClearsByPanelKind) {
    AppState state;
    state.set_refresh_error(PanelKind::kSessions,
                            Error{ErrorKind::kExternalCommandFailure, "tmux failed"});

    const auto* error = state.refresh_error(PanelKind::kSessions);
    ASSERT_NE(error, nullptr);
    EXPECT_EQ(error->message(), "tmux failed");
    EXPECT_EQ(state.refresh_error(PanelKind::kWindows), nullptr);

    state.clear_refresh_error(PanelKind::kSessions);

    EXPECT_EQ(state.refresh_error(PanelKind::kSessions), nullptr);
}

TEST(AppStateTest, FiltersAreIndependentByPanelKind) {
    AppState state;
    state.filter(PanelKind::kSessions).enter();
    EXPECT_TRUE(state.filter(PanelKind::kSessions).handle_key(KeyEvent{.ch = 'd'}));

    EXPECT_EQ(state.filter(PanelKind::kSessions).buffer(), "d");
    EXPECT_EQ(state.filter(PanelKind::kSnapshots).buffer(), "");
}

TEST(AppStateTest, SnapshotRestoreTransitionsAndCompletionCanBeTakenOnce) {
    AppState state;
    state.begin_snapshot_restore("/tmp/tmux_resurrect_20260503T150000.txt");

    EXPECT_EQ(state.snapshot_restore().status, SnapshotRestoreStatus::kRunning);
    ASSERT_TRUE(state.snapshot_restore().snapshot_path.has_value());

    state.finish_snapshot_restore(
        std::unexpected(Error{ErrorKind::kExternalCommandFailure, "restore failed"}));

    EXPECT_EQ(state.snapshot_restore().status, SnapshotRestoreStatus::kFailed);
    EXPECT_NE(state.snapshot_restore().message.find("restore failed"), std::string::npos);

    auto result = state.take_snapshot_restore_completion();
    ASSERT_TRUE(result.has_value());
    EXPECT_FALSE(result->has_value());
    EXPECT_FALSE(state.take_snapshot_restore_completion().has_value());
}

TEST(AppStateTest, CaptureRefreshTokenIsExplicitlyBumped) {
    AppState state;

    EXPECT_EQ(state.capture_refresh_token(), 0U);
    state.bump_capture_refresh_token();

    EXPECT_EQ(state.capture_refresh_token(), 1U);
}

TEST(AppStateTest, PanelKindNamesAreStable) {
    EXPECT_EQ(panel_kind_name(PanelKind::kStatus), "status");
    EXPECT_EQ(panel_kind_name(PanelKind::kMain), "main");
}

}  // namespace
}  // namespace lazytmux
