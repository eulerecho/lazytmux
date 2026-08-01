#include <lazytmux/ui/popups/input.hpp>

#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <utility>

namespace lazytmux::ui::popups {
namespace {

InputPopup popup(InputPopupConfig overrides = InputPopupConfig{
                     .popup =
                         PopupConfig{
                             .id = "input",
                             .title = "Input",
                             .cancel_enabled = true,
                             .cancel_action = std::nullopt,
                             .sizing = PopupSizing{.width = 64, .height = 12},
                         },
                     .prompt = "Name",
                     .initial_value = "",
                     .empty_submit_policy = EmptySubmitPolicy::kReject,
                     .submit =
                         [](std::string value) {
                             return ShowNotification{.tag = "input", .message = std::move(value)};
                         },
                     .completer = {},
                 }) {
    return InputPopup{std::move(overrides)};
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

TEST(InputPopupTest, TypingUpdatesValue) {
    auto input = popup();

    EXPECT_TRUE(input.handle_key(Key::character('a')).handled);
    EXPECT_TRUE(input.handle_key(Key::character('b')).handled);

    EXPECT_EQ(input.value(), "ab");
    EXPECT_EQ(input.cursor(), 2U);
}

TEST(InputPopupTest, EditingKeepsUnicodeGraphemesWhole) {
    for (const std::string glyph : {"é", "界", "e\u0301", "👩🏽‍💻", "🇺🇸"}) {
        SCOPED_TRACE(glyph);
        auto input = popup();
        (void)input.handle_key(Key::literal("a" + glyph + "b"));
        (void)input.handle_key(Key::named(KeyCode::kArrowLeft));
        EXPECT_EQ(input.cursor(), 1U + glyph.size());
        (void)input.handle_key(Key::named(KeyCode::kBackspace));
        EXPECT_EQ(input.value(), "ab");
        EXPECT_EQ(input.cursor(), 1U);

        input.insert_text(glyph);
        (void)input.handle_key(Key::named(KeyCode::kArrowLeft));
        EXPECT_EQ(input.cursor(), 1U);
        (void)input.handle_key(Key::named(KeyCode::kDelete));
        EXPECT_EQ(input.value(), "ab");
    }
}

TEST(InputPopupTest, LiteralControlsCannotSubmitOrCancel) {
    auto input = popup();
    const auto result = input.handle_key(Key::literal("q\r\ny\t\x03\x1b"));
    EXPECT_TRUE(result.handled);
    EXPECT_FALSE(result.should_close);
    EXPECT_FALSE(result.action.has_value());
    EXPECT_EQ(input.value(), "q y ");
    EXPECT_FALSE(input.closed());
}

TEST(InputPopupTest, ReplacesInvalidUtf8AndEditsAtHomeAndEnd) {
    auto input = popup();
    input.insert_text("a\xff");
    EXPECT_EQ(input.value(), "a�");
    (void)input.handle_key(Key::named(KeyCode::kHome));
    EXPECT_EQ(input.cursor(), 0U);
    (void)input.handle_key(Key::literal("界"));
    (void)input.handle_key(Key::named(KeyCode::kEnd));
    EXPECT_EQ(input.cursor(), input.value().size());
    (void)input.handle_key(Key::named(KeyCode::kBackspace));
    EXPECT_EQ(input.value(), "界a");
}

TEST(InputPopupTest, CombiningInsertionAndDeletionKeepCursorOnBoundary) {
    auto input = popup();
    input.insert_text("e");
    input.insert_text("\u0301");
    (void)input.handle_key(Key::named(KeyCode::kArrowLeft));
    EXPECT_EQ(input.cursor(), 0U);
    (void)input.handle_key(Key::named(KeyCode::kDelete));
    EXPECT_TRUE(input.value().empty());
}

TEST(InputPopupTest, DeletionResegmentsNewlyAdjacentRegionalIndicators) {
    auto input = popup();
    input.insert_text("🇺x🇸");
    (void)input.handle_key(Key::named(KeyCode::kArrowLeft));
    (void)input.handle_key(Key::named(KeyCode::kBackspace));
    EXPECT_EQ(input.value(), "🇺🇸");
    EXPECT_EQ(input.cursor(), input.value().size());
    (void)input.handle_key(Key::named(KeyCode::kBackspace));
    EXPECT_TRUE(input.value().empty());
}

TEST(InputPopupTest, LongInputScrollsToVisibleCursor) {
    auto input = popup();
    input.insert_text(std::string(200, 'x') + "tail");
    EXPECT_NE(render_to_string(input.render(true)).find("tail"), std::string::npos);
    (void)input.handle_key(Key::named(KeyCode::kHome));
    input.insert_text("head");
    EXPECT_NE(render_to_string(input.render(true)).find("head"), std::string::npos);
}

TEST(InputPopupTest, CursorMovementInsertsAtCursor) {
    auto input = popup();
    input.insert_text("ab");
    (void)input.handle_key(Key::named(KeyCode::kArrowLeft));
    (void)input.handle_key(Key::character('X'));

    EXPECT_EQ(input.value(), "aXb");
    EXPECT_EQ(input.cursor(), 2U);
}

TEST(InputPopupTest, BackspaceAndDeleteEditAroundCursor) {
    auto input = popup();
    input.insert_text("abc");
    (void)input.handle_key(Key::named(KeyCode::kArrowLeft));
    (void)input.handle_key(Key::named(KeyCode::kBackspace));

    EXPECT_EQ(input.value(), "ac");
    EXPECT_EQ(input.cursor(), 1U);

    (void)input.handle_key(Key::named(KeyCode::kDelete));
    EXPECT_EQ(input.value(), "a");
}

TEST(InputPopupTest, CtrlUAndCtrlWMatchTextFilterBehavior) {
    auto input = popup();
    input.insert_text("foo bar baz");
    (void)input.handle_key(Key::character('w', true));

    EXPECT_EQ(input.value(), "foo bar ");

    (void)input.handle_key(Key::character('u', true));
    EXPECT_EQ(input.value(), "");
    EXPECT_EQ(input.cursor(), 0U);
}

TEST(InputPopupTest, WordDeleteHandlesLongPasteAndCombiningWhitespace) {
    auto input = popup();
    input.insert_text("keep " + std::string(65536, 'x'));
    (void)input.handle_key(Key::character('w', true));
    EXPECT_EQ(input.value(), "keep ");
    input.insert_text("\u0301界");
    (void)input.handle_key(Key::character('w', true));
    EXPECT_EQ(input.value(), "keep \u0301");
}

TEST(InputPopupTest, EmptySubmitPolicyRejectsOrAllowsExplicitly) {
    auto rejected = popup();
    const auto rejected_result = rejected.handle_key(Key::named(KeyCode::kEnter));
    EXPECT_TRUE(rejected_result.handled);
    EXPECT_FALSE(rejected_result.should_close);
    EXPECT_FALSE(rejected_result.action.has_value());

    auto allowed_config = InputPopupConfig{
        .popup =
            PopupConfig{
                .id = "input",
                .title = "Input",
                .cancel_enabled = true,
                .cancel_action = std::nullopt,
                .sizing = PopupSizing{.width = 64, .height = 12},
            },
        .prompt = "Name",
        .initial_value = "",
        .empty_submit_policy = EmptySubmitPolicy::kAllow,
        .submit =
            [](std::string value) {
                return ShowNotification{.tag = "input", .message = std::move(value)};
            },
        .completer = {},
    };
    auto allowed = popup(std::move(allowed_config));

    const auto allowed_result = allowed.handle_key(Key::named(KeyCode::kEnter));

    EXPECT_TRUE(allowed_result.should_close);
    ASSERT_NE(notification_from(allowed_result), nullptr);
    EXPECT_EQ(notification_from(allowed_result)->message, "");
}

TEST(InputPopupTest, CompleterCanReplaceValue) {
    auto config = InputPopupConfig{
        .popup =
            PopupConfig{
                .id = "input",
                .title = "Input",
                .cancel_enabled = true,
                .cancel_action = std::nullopt,
                .sizing = PopupSizing{.width = 64, .height = 12},
            },
        .prompt = "Name",
        .initial_value = "de",
        .empty_submit_policy = EmptySubmitPolicy::kReject,
        .submit =
            [](std::string value) {
                return ShowNotification{.tag = "input", .message = std::move(value)};
            },
        .completer = [](std::string_view value) -> std::optional<std::string> {
            if (value == "de") {
                return "dev";
            }
            return std::nullopt;
        },
    };
    auto input = popup(std::move(config));

    EXPECT_TRUE(input.handle_key(Key::named(KeyCode::kTab)).handled);

    EXPECT_EQ(input.value(), "dev");
    EXPECT_EQ(input.cursor(), 3U);
}

TEST(InputPopupTest, EscapeCancelsWithoutSubmit) {
    auto input = popup();
    input.insert_text("dev");

    const auto result = input.handle_key(Key::named(KeyCode::kEscape));

    EXPECT_TRUE(result.should_close);
    EXPECT_FALSE(result.action.has_value());
    EXPECT_TRUE(input.closed());
}

TEST(InputPopupTest, PastedMultiCharacterInputKeepsCursorPosition) {
    auto input = popup();
    input.insert_text("ac");
    (void)input.handle_key(Key::named(KeyCode::kArrowLeft));

    input.insert_text("123");

    EXPECT_EQ(input.value(), "a123c");
    EXPECT_EQ(input.cursor(), 4U);
}

TEST(InputPopupTest, RenderSmokeIncludesLongPromptAndValueAtMinimumSize) {
    auto config = InputPopupConfig{
        .popup =
            PopupConfig{
                .id = "input",
                .title = "Input",
                .cancel_enabled = true,
                .cancel_action = std::nullopt,
                .sizing = PopupSizing{.width = 70, .height = 12},
            },
        .prompt = "Type a long replacement name for the selected session before continuing",
        .initial_value = "very-long-session-name",
        .empty_submit_policy = EmptySubmitPolicy::kReject,
        .submit =
            [](std::string value) {
                return ShowNotification{.tag = "input", .message = std::move(value)};
            },
        .completer = {},
    };
    auto input = popup(std::move(config));

    const auto rendered = render_to_string(input.render(true));

    EXPECT_NE(rendered.find("Type a long replacement"), std::string::npos);
    EXPECT_NE(rendered.find("very-long-session-name"), std::string::npos);
}

}  // namespace
}  // namespace lazytmux::ui::popups
