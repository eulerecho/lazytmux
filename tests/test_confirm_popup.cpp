#include <lazytmux/ui/popups/confirm.hpp>

#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <utility>

namespace lazytmux::ui::popups {
namespace {

ConfirmPopup popup(std::string prompt = "Delete this session?") {
    return ConfirmPopup{ConfirmPopupConfig{
        .popup =
            PopupConfig{
                .id = "confirm-delete",
                .title = "Confirm",
                .cancel_enabled = true,
                .cancel_action = std::nullopt,
                .sizing = PopupSizing{.width = 64, .height = 12},
            },
        .prompt = std::move(prompt),
        .yes_action = ShowNotification{.tag = "confirm", .message = "yes"},
        .no_action = ShowNotification{.tag = "confirm", .message = "no"},
        .initial_selection = ConfirmSelection::kNo,
    }};
}

const ShowNotification* notification_from(const PopupResult& result) {
    if (!result.action.has_value()) {
        return nullptr;
    }
    return std::get_if<ShowNotification>(&*result.action);
}

std::string render_to_string(ftxui::Element element, int width = 100, int height = 30) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, std::move(element));
    return screen.ToString();
}

TEST(ConfirmPopupTest, DefaultSelectionIsNo) {
    auto confirm = popup();

    EXPECT_EQ(confirm.selected(), ConfirmSelection::kNo);
}

TEST(ConfirmPopupTest, ToggleChangesSelectedAction) {
    auto confirm = popup();

    EXPECT_TRUE(confirm.handle_key(Key::named(KeyCode::kArrowRight)).handled);

    EXPECT_EQ(confirm.selected(), ConfirmSelection::kYes);
}

TEST(ConfirmPopupTest, EnterEmitsSelectedAction) {
    auto confirm = popup();
    (void)confirm.handle_key(Key::named(KeyCode::kTab));

    const auto result = confirm.handle_key(Key::named(KeyCode::kEnter));

    EXPECT_TRUE(result.handled);
    EXPECT_TRUE(result.should_close);
    ASSERT_NE(notification_from(result), nullptr);
    EXPECT_EQ(notification_from(result)->message, "yes");
}

TEST(ConfirmPopupTest, EnterOnDefaultNoEmitsNoAction) {
    auto confirm = popup();

    const auto result = confirm.handle_key(Key::named(KeyCode::kEnter));

    ASSERT_NE(notification_from(result), nullptr);
    EXPECT_EQ(notification_from(result)->message, "no");
}

TEST(ConfirmPopupTest, EscapeCancelsWithoutSubmitAction) {
    auto confirm = popup();

    const auto result = confirm.handle_key(Key::named(KeyCode::kEscape));

    EXPECT_TRUE(result.handled);
    EXPECT_TRUE(result.should_close);
    EXPECT_FALSE(result.action.has_value());
    EXPECT_TRUE(confirm.closed());
}

TEST(ConfirmPopupTest, RepeatedEnterAfterCloseIsIgnored) {
    auto confirm = popup();
    (void)confirm.handle_key(Key::named(KeyCode::kEnter));

    const auto result = confirm.handle_key(Key::named(KeyCode::kEnter));

    EXPECT_TRUE(result.handled);
    EXPECT_FALSE(result.should_close);
    EXPECT_FALSE(result.action.has_value());
}

TEST(ConfirmPopupTest, RenderSmokeIncludesLongPromptAtMinimumSize) {
    auto confirm =
        popup("Delete this very long session name with many panes and windows from the workspace?");

    const auto rendered = render_to_string(confirm.render(true));

    EXPECT_NE(rendered.find("Confirm"), std::string::npos);
    EXPECT_NE(rendered.find("Delete this very long session"), std::string::npos);
    EXPECT_NE(rendered.find("No"), std::string::npos);
    EXPECT_NE(rendered.find("Yes"), std::string::npos);
}

}  // namespace
}  // namespace lazytmux::ui::popups
