#include <lazytmux/ui/popups/list_picker.hpp>

#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace lazytmux::ui::popups {
namespace {

ListPickerPopup<int> picker(std::vector<Choice<int>> choices,
                            FilterMode filter_mode = FilterMode::kEnabled) {
    return ListPickerPopup<int>{ListPickerPopupConfig<int>{
        .popup =
            PopupConfig{
                .id = "picker",
                .title = "Pick",
                .cancel_enabled = true,
                .cancel_action = std::nullopt,
                .sizing = PopupSizing{.width = 70, .height = 14},
            },
        .choices = std::move(choices),
        .filter_mode = filter_mode,
        .empty_text = "No choices",
        .submit =
            [](const int& value) {
                return ShowNotification{.tag = "pick", .message = std::to_string(value)};
            },
    }};
}

std::vector<Choice<int>> choices() {
    return {
        Choice<int>{.id = "dev", .value = 1, .label = "dev", .description = "attached"},
        Choice<int>{.id = "ops", .value = 2, .label = "ops", .description = "detached"},
        Choice<int>{.id = "notes",
                    .value = 3,
                    .label = "notes",
                    .description = "disabled",
                    .enabled = false},
        Choice<int>{.id = "scratch", .value = 4, .label = "scratch", .description = "tmp"},
    };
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

TEST(ListPickerPopupTest, SelectionClampsToVisibleEnabledItems) {
    auto list = picker({
        Choice<int>{
            .id = "disabled", .value = 1, .label = "disabled", .description = "", .enabled = false},
        Choice<int>{.id = "enabled", .value = 2, .label = "enabled", .description = ""},
    });

    ASSERT_TRUE(list.selected_label().has_value());
    EXPECT_EQ(*list.selected_label(), "enabled");
}

TEST(ListPickerPopupTest, FilteringPreservesStableOrder) {
    auto list = picker(choices());

    (void)list.handle_key(Key::character('o'));

    EXPECT_EQ(list.visible_labels(), (std::vector<std::string>{"ops", "notes"}));
}

TEST(ListPickerPopupTest, UnicodePasteAndDeletionDoNotSubmit) {
    auto list =
        picker({Choice<int>{.id = "one", .value = 1, .label = "界e\u0301", .description = ""}});
    const auto pasted = list.handle_key(Key::literal("界e\u0301"));
    EXPECT_TRUE(pasted.handled);
    EXPECT_FALSE(pasted.should_close);
    EXPECT_FALSE(pasted.action);
    ASSERT_EQ(list.visible_labels().size(), 1U);
    (void)list.handle_key(Key::named(KeyCode::kBackspace));
    EXPECT_EQ(list.filter(), "界");
}

TEST(ListPickerPopupTest, NoMatchStateIsSafe) {
    auto list = picker(choices());
    (void)list.handle_key(Key::character('z'));
    (void)list.handle_key(Key::character('z'));

    EXPECT_TRUE(list.visible_labels().empty());
    EXPECT_FALSE(list.selected_label().has_value());
    const auto result = list.handle_key(Key::named(KeyCode::kEnter));
    EXPECT_TRUE(result.handled);
    EXPECT_FALSE(result.action.has_value());
}

TEST(ListPickerPopupTest, DisabledChoiceCannotSubmit) {
    auto list = picker({
        Choice<int>{
            .id = "disabled", .value = 1, .label = "disabled", .description = "", .enabled = false},
    });

    const auto result = list.handle_key(Key::named(KeyCode::kEnter));

    EXPECT_TRUE(result.handled);
    EXPECT_FALSE(result.should_close);
    EXPECT_FALSE(result.action.has_value());
}

TEST(ListPickerPopupTest, SubmitActionReceivesOriginalValue) {
    auto list = picker(choices());
    (void)list.handle_key(Key::named(KeyCode::kArrowDown));

    const auto result = list.handle_key(Key::named(KeyCode::kEnter));

    ASSERT_NE(notification_from(result), nullptr);
    EXPECT_EQ(notification_from(result)->message, "2");
}

TEST(ListPickerPopupTest, MovementKeysJumpWithinEnabledChoices) {
    auto list = picker(choices(), FilterMode::kDisabled);

    (void)list.handle_key(Key::named(KeyCode::kEnd));
    EXPECT_EQ(*list.selected_label(), "scratch");
    (void)list.handle_key(Key::named(KeyCode::kArrowUp));
    EXPECT_EQ(*list.selected_label(), "ops");
    (void)list.handle_key(Key::named(KeyCode::kHome));
    EXPECT_EQ(*list.selected_label(), "dev");
}

TEST(ListPickerPopupTest, BackspaceUpdatesFilter) {
    auto list = picker(choices());
    (void)list.handle_key(Key::character('o'));
    (void)list.handle_key(Key::character('p'));

    EXPECT_EQ(list.visible_labels(), (std::vector<std::string>{"ops"}));

    (void)list.handle_key(Key::named(KeyCode::kBackspace));
    EXPECT_EQ(list.filter(), "o");
    EXPECT_EQ(list.visible_labels(), (std::vector<std::string>{"ops", "notes"}));
}

TEST(ListPickerPopupTest, EscapeCancels) {
    auto list = picker(choices());

    const auto result = list.handle_key(Key::named(KeyCode::kEscape));

    EXPECT_TRUE(result.should_close);
    EXPECT_FALSE(result.action.has_value());
}

TEST(ListPickerPopupTest, RenderSmokeIncludesLongRowsAtMinimumSize) {
    auto list = picker({
        Choice<int>{.id = "long",
                    .value = 1,
                    .label = "very-long-session-name",
                    .description = "description with enough words to exercise clipping"},
        Choice<int>{.id = "disabled",
                    .value = 2,
                    .label = "disabled-choice",
                    .description = "not selectable",
                    .enabled = false},
    });

    const auto rendered = render_to_string(list.render(true));

    EXPECT_NE(rendered.find("very-long-session-name"), std::string::npos);
    EXPECT_NE(rendered.find("disabled-choice"), std::string::npos);
}

}  // namespace
}  // namespace lazytmux::ui::popups
