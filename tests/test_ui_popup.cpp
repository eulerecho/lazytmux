#include <lazytmux/ui/popup.hpp>

#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <string>
#include <utility>

namespace lazytmux::ui {
namespace {

PopupConfig config(std::string id = "confirm", std::string title = "Confirm") {
    return PopupConfig{
        .id = std::move(id),
        .title = std::move(title),
        .cancel_enabled = true,
        .cancel_action = std::nullopt,
        .sizing = PopupSizing{.width = 64, .height = 14},
    };
}

std::string render_to_string(ftxui::Element element, int width = 100, int height = 30) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, std::move(element));
    return screen.ToString();
}

TEST(PopupStateTest, CancelClosesWithoutActionByDefault) {
    PopupState popup{config()};

    const auto result = popup.cancel();

    EXPECT_TRUE(result.handled);
    EXPECT_TRUE(result.should_close);
    EXPECT_FALSE(result.action.has_value());
    EXPECT_TRUE(popup.closed());
}

TEST(PopupStateTest, CancelCanEmitConfiguredAction) {
    auto cfg = config();
    cfg.cancel_action = ShowNotification{.tag = "cancel", .message = "cancelled"};
    PopupState popup{std::move(cfg)};

    const auto result = popup.cancel();

    EXPECT_TRUE(result.handled);
    EXPECT_TRUE(result.should_close);
    ASSERT_TRUE(result.action.has_value());
    const auto* notification = std::get_if<ShowNotification>(&*result.action);
    ASSERT_NE(notification, nullptr);
    EXPECT_EQ(notification->message, "cancelled");
}

TEST(PopupStateTest, SubmitEmitsExactlyOneAction) {
    PopupState popup{config()};

    const auto result = popup.submit(ShowNotification{.tag = "submit", .message = "submitted"});

    EXPECT_TRUE(result.handled);
    EXPECT_TRUE(result.should_close);
    ASSERT_TRUE(result.action.has_value());
    EXPECT_NE(std::get_if<ShowNotification>(&*result.action), nullptr);
    EXPECT_TRUE(popup.closed());
}

TEST(PopupStateTest, RepeatedSubmitAfterCloseIsIgnored) {
    PopupState popup{config()};

    (void)popup.submit(ShowNotification{.tag = "submit", .message = "submitted"});
    const auto result = popup.submit(ShowNotification{.tag = "again", .message = "again"});

    EXPECT_TRUE(result.handled);
    EXPECT_FALSE(result.should_close);
    EXPECT_FALSE(result.action.has_value());
}

TEST(PopupStateTest, CommonEscapeAndCtrlCCancel) {
    PopupState escape_popup{config()};
    PopupState ctrl_c_popup{config()};

    EXPECT_TRUE(escape_popup.handle_common_key(Key::named(KeyCode::kEscape)).should_close);
    EXPECT_TRUE(ctrl_c_popup.handle_common_key(Key::character('c', true)).should_close);
}

TEST(PopupStateTest, CancelCanBeDisabled) {
    auto cfg = config();
    cfg.cancel_enabled = false;
    PopupState popup{std::move(cfg)};

    const auto result = popup.handle_common_key(Key::named(KeyCode::kEscape));

    EXPECT_FALSE(result.handled);
    EXPECT_FALSE(result.should_close);
    EXPECT_FALSE(popup.closed());
}

TEST(PopupStateTest, RenderSmokeHandlesLongTextAtMinimumSize) {
    PopupState popup{config("long", "Very long popup title that should stay inside the frame")};

    const auto rendered = render_to_string(popup.render_frame(
        ftxui::vbox({
            ftxui::text("Long prompt body that should render without corrupting the frame"),
            ftxui::text("Body"),
        }),
        true));

    EXPECT_NE(rendered.find("Very long popup title"), std::string::npos);
    EXPECT_NE(rendered.find("Body"), std::string::npos);
}

TEST(PopupStateTest, OverlayClearsTextBeneathWhitespace) {
    PopupState popup{config()};
    ftxui::Elements background;
    for (int row = 0; row < 30; ++row) {
        background.push_back(ftxui::text(std::string(100, 'x')));
    }
    const auto rendered = render_to_string(ftxui::dbox({
        ftxui::vbox(std::move(background)),
        popup.render_frame(ftxui::paragraph("Session name"), true) | ftxui::center,
    }));
    EXPECT_NE(rendered.find("Session name"), std::string::npos);
    EXPECT_EQ(rendered.find("Sessionxname"), std::string::npos);
}

}  // namespace
}  // namespace lazytmux::ui
