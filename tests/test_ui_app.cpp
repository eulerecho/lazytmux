#include <lazytmux/ui/app.hpp>

#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <utility>

namespace lazytmux::ui {
namespace {

ftxui::Element label(std::string text) {
    return ftxui::text(std::move(text));
}

std::string render_to_string(const App& app,
                             int width = kDefaultMinWidth,
                             int height = kDefaultMinHeight) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, app.render(width, height));
    return screen.ToString();
}

PanelSpec panel(std::string id, int* key_count = nullptr, int* render_count = nullptr) {
    return PanelSpec{
        .id = PanelId{id},
        .render =
            [id, render_count](bool focused) {
                if (render_count != nullptr) {
                    ++*render_count;
                }
                return label((focused ? "*" : "") + id);
            },
        .handle_key = [key_count](const Key&) -> std::optional<Action> {
            if (key_count != nullptr) {
                ++*key_count;
            }
            return std::nullopt;
        },
    };
}

TEST(AppTest, FocusedPanelReceivesUnhandledKey) {
    App app;
    int sessions_keys = 0;
    int details_keys = 0;
    app.register_panel(panel("sessions", &sessions_keys));
    app.register_panel(panel("details", &details_keys));

    EXPECT_FALSE(app.handle_key(Key::character('x'), 100));

    EXPECT_EQ(sessions_keys, 1);
    EXPECT_EQ(details_keys, 0);
}

TEST(AppTest, KeybindActionBypassesPanelEvent) {
    App app;
    int panel_keys = 0;
    app.register_panel(panel("sessions", &panel_keys));
    ASSERT_TRUE(
        app.keymap().bind(KeyScope::global(), KeyChord::single(Key::character('q')), Quit{}));

    EXPECT_TRUE(app.handle_key(Key::character('q'), 100));

    EXPECT_TRUE(app.quit_requested());
    EXPECT_EQ(panel_keys, 0);
}

TEST(AppTest, FocusPanelActionSelectsMatchingPanel) {
    App app;
    int sessions_keys = 0;
    int details_keys = 0;
    app.register_panel(panel("sessions", &sessions_keys));
    app.register_panel(panel("details", &details_keys));
    ASSERT_TRUE(app.keymap().bind(
        KeyScope::global(), KeyChord::single(Key::character('2')), FocusPanel{.id = "details"}));

    EXPECT_TRUE(app.handle_key(Key::character('2'), 100));

    ASSERT_TRUE(app.focus().current().has_value());
    EXPECT_EQ(app.focus().current()->as_str(), "details");
    EXPECT_EQ(sessions_keys, 0);
    EXPECT_EQ(details_keys, 0);
}

TEST(AppTest, ActionHandlerCanOpenPopup) {
    App app;
    app.register_panel(panel("sessions"));
    app.register_popup(PopupSpec{
        .id = "help",
        .render = [](bool) { return label("Help Popup"); },
        .handle_key = [](const Key&) { return PopupResult::unhandled(); },
    });
    ASSERT_TRUE(app.keymap().bind(
        KeyScope::global(), KeyChord::single(Key::character('?')), OpenPopup{.id = "help"}));

    EXPECT_TRUE(app.handle_key(Key::character('?'), 100));

    EXPECT_EQ(app.top_popup(), "help");
    EXPECT_NE(render_to_string(app).find("Help Popup"), std::string::npos);
}

TEST(AppTest, PopupReceivesEventsBeforePanels) {
    App app;
    int panel_keys = 0;
    int popup_keys = 0;
    app.register_panel(panel("sessions", &panel_keys));
    app.register_popup(PopupSpec{
        .id = "help",
        .render = [](bool) { return label("Help Popup"); },
        .handle_key =
            [&popup_keys](const Key&) {
                ++popup_keys;
                return PopupResult::unhandled();
            },
    });
    ASSERT_TRUE(app.open_popup("help"));

    EXPECT_FALSE(app.handle_key(Key::character('x'), 100));

    EXPECT_EQ(popup_keys, 1);
    EXPECT_EQ(panel_keys, 0);
}

TEST(AppTest, NotificationSweepRunsOnTick) {
    App app;
    (void)app.notifications().push(NotificationRequest{
        .text = "old",
        .severity = NotificationSeverity::kInfo,
        .created_ms = 100,
        .ttl_ms = 10,
        .tag = std::nullopt,
    });

    app.tick(110);

    EXPECT_TRUE(app.notifications().empty());
}

TEST(AppTest, TooSmallTerminalBypassesNormalPanelLayout) {
    App app;
    int render_count = 0;
    app.register_panel(panel("sessions", nullptr, &render_count));

    const auto rendered = render_to_string(app, kDefaultMinWidth - 1, kDefaultMinHeight);

    EXPECT_EQ(render_count, 0);
    EXPECT_NE(rendered.find("Terminal too small"), std::string::npos);
    EXPECT_EQ(rendered.find("sessions"), std::string::npos);
}

TEST(AppTest, RenderDrawsRegisteredPanelsAndPopupAboveThem) {
    App app;
    app.register_panel(panel("sessions"));
    app.register_panel(panel("details"));
    app.register_popup(PopupSpec{
        .id = "help",
        .render = [](bool) { return label("Help Popup"); },
        .handle_key = [](const Key&) { return PopupResult::unhandled(); },
    });
    ASSERT_TRUE(app.open_popup("help"));

    const auto rendered = render_to_string(app);

    EXPECT_NE(rendered.find("sessions"), std::string::npos);
    EXPECT_NE(rendered.find("details"), std::string::npos);
    EXPECT_NE(rendered.find("Help Popup"), std::string::npos);
}

TEST(AppTest, LargerThanMinimumRendersPanels) {
    App app;
    app.register_panel(panel("sessions"));

    const auto rendered = render_to_string(app, kDefaultMinWidth + 20, kDefaultMinHeight + 10);

    EXPECT_NE(rendered.find("sessions"), std::string::npos);
}

TEST(AppTest, PopupResultCanClosePopupAndDispatchAction) {
    App app;
    app.register_panel(panel("sessions"));
    app.register_popup(PopupSpec{
        .id = "help",
        .render = [](bool) { return label("Help Popup"); },
        .handle_key =
            [](const Key&) {
                return PopupResult::emit(ShowNotification{.tag = "help", .message = "closed"});
            },
    });
    ASSERT_TRUE(app.open_popup("help"));

    EXPECT_TRUE(app.handle_key(Key::character('x'), 100));

    EXPECT_FALSE(app.top_popup().has_value());
    ASSERT_EQ(app.notifications().active().size(), 1U);
    EXPECT_EQ(app.notifications().active()[0].text, "closed");
}

}  // namespace
}  // namespace lazytmux::ui
