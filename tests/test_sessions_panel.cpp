#include <lazytmux/panels/sessions.hpp>

#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lazytmux::panels {
namespace {

struct FakeRunner {
    Result<std::string> output{std::string{}};
    std::vector<std::vector<std::string>> calls;

    [[nodiscard]] tmux::CommandRunner command_runner() {
        return tmux::CommandRunner{
            .run = [this](std::span<const std::string> args,
                          const tmux::RunConfig&) -> Result<std::string> {
                calls.push_back(std::vector<std::string>{args.begin(), args.end()});
                return output;
            },
            .run_status = [](std::span<const std::string>, const tmux::RunConfig&) -> Result<bool> {
                return true;
            },
        };
    }
};

tmux::Session session(std::string name, std::string id, bool attached = false) {
    return tmux::Session{
        .id = tmux::SessionId::from_validated(std::move(id)),
        .name = tmux::SessionName::from_validated(std::move(name)),
        .windows = 2,
        .attached = attached,
        .last_activity_unix = 100,
    };
}

std::string render_to_string(ftxui::Element element, int width = 100, int height = 30) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, std::move(element));
    return screen.ToString();
}

TEST(SessionsPanelTest, RefreshSuccessPopulatesSessions) {
    AppState state;
    FakeRunner fake;
    fake.output = "$1|||dev|||2|||1|||100\n$2|||ops|||1|||0|||90\n";
    SessionsPanel panel{state, fake.command_runner()};

    auto result = panel.refresh();

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_EQ(state.sessions().size(), 2U);
    EXPECT_EQ(state.sessions()[0].name.as_str(), "dev");
    ASSERT_TRUE(state.selected_session().has_value());
    EXPECT_EQ(state.selected_session()->as_str(), "dev");
    ASSERT_EQ(fake.calls.size(), 1U);
}

TEST(SessionsPanelTest, RefreshFailurePreservesOldDataAndStoresError) {
    AppState state;
    state.replace_sessions({session("dev", "$1")});
    FakeRunner fake;
    fake.output = std::unexpected(Error{ErrorKind::kExternalCommandFailure, "list failed"});
    SessionsPanel panel{state, fake.command_runner()};

    auto result = panel.refresh();

    EXPECT_FALSE(result.has_value());
    ASSERT_EQ(state.sessions().size(), 1U);
    EXPECT_EQ(state.sessions()[0].name.as_str(), "dev");
    const auto* error = state.refresh_error(PanelKind::kSessions);
    ASSERT_NE(error, nullptr);
    EXPECT_NE(error->message().find("list failed"), std::string::npos);
}

TEST(SessionsPanelTest, FrecencyScoreChangesOrdering) {
    AppState state;
    FakeRunner fake;
    fake.output = "$1|||dev|||2|||0|||100\n$2|||ops|||1|||0|||90\n";
    SessionsPanel panel{state, fake.command_runner()};
    frecency::Index index;
    index.visit(tmux::SessionName::from_validated("ops"), 1000);
    panel.set_frecency_index(std::move(index), 1000);

    auto result = panel.refresh();

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_EQ(state.sessions().size(), 2U);
    EXPECT_EQ(state.sessions()[0].name.as_str(), "ops");
}

TEST(SessionsPanelTest, FilterNarrowsRenderedList) {
    AppState state;
    state.replace_sessions({session("dev", "$1"), session("ops", "$2"), session("notes", "$3")});
    state.filter(PanelKind::kSessions).enter();
    ASSERT_TRUE(state.filter(PanelKind::kSessions).handle_key(KeyEvent{.ch = 'o'}));
    SessionsPanel panel{state};

    const auto rendered = render_to_string(panel.render(true));

    EXPECT_EQ(rendered.find("dev"), std::string::npos);
    EXPECT_NE(rendered.find("ops"), std::string::npos);
    EXPECT_NE(rendered.find("notes"), std::string::npos);
}

TEST(SessionsPanelTest, SelectedSessionSurvivesRefresh) {
    AppState state;
    state.replace_sessions({session("dev", "$1"), session("ops", "$2")});
    ASSERT_TRUE(state.select_session(tmux::SessionName::from_validated("ops")));
    FakeRunner fake;
    fake.output = "$3|||notes|||1|||0|||100\n$2|||ops|||1|||0|||90\n";
    SessionsPanel panel{state, fake.command_runner()};

    auto result = panel.refresh();

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_TRUE(state.selected_session().has_value());
    EXPECT_EQ(state.selected_session()->as_str(), "ops");
}

TEST(SessionsPanelTest, MissingSelectedSessionChoosesFirstRefreshedSession) {
    AppState state;
    state.replace_sessions({session("dev", "$1"), session("ops", "$2")});
    ASSERT_TRUE(state.select_session(tmux::SessionName::from_validated("ops")));
    FakeRunner fake;
    fake.output = "$3|||notes|||1|||0|||100\n$1|||dev|||1|||0|||90\n";
    SessionsPanel panel{state, fake.command_runner()};

    auto result = panel.refresh();

    ASSERT_TRUE(result.has_value()) << result.error().display();
    ASSERT_TRUE(state.selected_session().has_value());
    EXPECT_EQ(state.selected_session()->as_str(), "notes");
}

TEST(SessionsPanelTest, NavigationUpdatesSharedSelectedSession) {
    AppState state;
    state.replace_sessions({session("dev", "$1"), session("ops", "$2")});
    SessionsPanel panel{state};

    (void)panel.handle_key(ui::Key::named(ui::KeyCode::kArrowDown));

    ASSERT_TRUE(state.selected_session().has_value());
    EXPECT_EQ(state.selected_session()->as_str(), "ops");
}

TEST(SessionsPanelTest, RenderScrollsSelectedSessionIntoView) {
    AppState state;
    std::vector<tmux::Session> sessions;
    sessions.reserve(24);
    for (int index = 0; index < 24; ++index) {
        sessions.push_back(
            session("session" + std::to_string(index), "$" + std::to_string(index + 1)));
    }
    state.replace_sessions(std::move(sessions));
    SessionsPanel panel{state};

    for (int index = 0; index < 15; ++index) {
        (void)panel.handle_key(ui::Key::named(ui::KeyCode::kArrowDown));
    }
    const auto rendered = render_to_string(panel.render_body(true), 80, 6);

    EXPECT_NE(rendered.find("session15"), std::string::npos);
}

TEST(SessionsPanelTest, RenderSmokeHandlesEmptyStateAtMinimumSize) {
    AppState state;
    SessionsPanel panel{state};

    const auto rendered = render_to_string(panel.render(false));

    EXPECT_NE(rendered.find("Sessions"), std::string::npos);
    EXPECT_NE(rendered.find("No sessions"), std::string::npos);
}

}  // namespace
}  // namespace lazytmux::panels
