#include <lazytmux/ui/popups/help.hpp>

#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace lazytmux::ui::popups {
namespace {

HelpPopup popup(std::vector<HelpCommand> commands, std::size_t visible_rows = 6) {
    return HelpPopup{HelpPopupConfig{
        .popup =
            PopupConfig{
                .id = "help",
                .title = "Help",
                .cancel_enabled = true,
                .cancel_action = std::nullopt,
                .sizing = PopupSizing{.width = 74, .height = 16},
            },
        .commands = std::move(commands),
        .empty_text = "No commands",
        .visible_rows = visible_rows,
    }};
}

std::string render_to_string(ftxui::Element element, int width = 100, int height = 30) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, std::move(element));
    return screen.ToString();
}

TEST(HelpPopupTest, CommandsSortAndGroupDeterministically) {
    auto help = popup({
        HelpCommand{.scope = "sessions", .key = "x", .description = "kill"},
        HelpCommand{.scope = "", .key = "q", .description = "quit"},
        HelpCommand{.scope = "sessions", .key = "a", .description = "attach"},
    });

    ASSERT_EQ(help.commands().size(), 3U);
    EXPECT_EQ(help.commands()[0].scope, "");
    EXPECT_EQ(help.commands()[0].key, "q");
    EXPECT_EQ(help.commands()[1].scope, "sessions");
    EXPECT_EQ(help.commands()[1].key, "a");
    EXPECT_EQ(help.commands()[2].key, "x");
}

TEST(HelpPopupTest, ScrollOffsetClamps) {
    auto help = popup(
        {
            HelpCommand{.scope = "", .key = "1", .description = "one"},
            HelpCommand{.scope = "", .key = "2", .description = "two"},
            HelpCommand{.scope = "", .key = "3", .description = "three"},
            HelpCommand{.scope = "", .key = "4", .description = "four"},
            HelpCommand{.scope = "", .key = "5", .description = "five"},
        },
        3);

    (void)help.handle_key(Key::named(KeyCode::kPageDown));
    (void)help.handle_key(Key::named(KeyCode::kPageDown));

    EXPECT_EQ(help.scroll_offset(), 3U);

    (void)help.handle_key(Key::named(KeyCode::kPageUp));
    EXPECT_EQ(help.scroll_offset(), 0U);
}

TEST(HelpPopupTest, EmptyCommandListRendersSafeState) {
    auto help = popup({});

    const auto rendered = render_to_string(help.render(true));

    EXPECT_NE(rendered.find("No commands"), std::string::npos);
}

TEST(HelpPopupTest, LongDescriptionsDoNotCorruptTableLayout) {
    auto help = popup({
        HelpCommand{
            .scope = "",
            .key = "Ctrl-r",
            .description = "refresh every visible panel and keep notifications in the same popup"},
        HelpCommand{.scope = "sessions", .key = "Enter", .description = "attach selected session"},
    });

    const auto rendered = render_to_string(help.render(true));

    EXPECT_NE(rendered.find("Ctrl-r"), std::string::npos);
    EXPECT_NE(rendered.find("refresh every visible panel"), std::string::npos);
    EXPECT_NE(rendered.find("Enter"), std::string::npos);
    EXPECT_NE(rendered.find("attach selected session"), std::string::npos);
}

TEST(HelpPopupTest, RenderSmokePreservesGlobalAndScopedColumnsAtMinimumSize) {
    auto help = popup({
        HelpCommand{.scope = "", .key = "q", .description = "quit"},
        HelpCommand{.scope = "details", .key = "?", .description = "show help"},
    });

    const auto rendered = render_to_string(help.render(true));

    EXPECT_NE(rendered.find("global"), std::string::npos);
    EXPECT_NE(rendered.find("q"), std::string::npos);
    EXPECT_NE(rendered.find("quit"), std::string::npos);
    EXPECT_NE(rendered.find("details"), std::string::npos);
    EXPECT_NE(rendered.find("?"), std::string::npos);
    EXPECT_NE(rendered.find("show help"), std::string::npos);
}

TEST(HelpPopupTest, EscapeCancels) {
    auto help = popup({HelpCommand{.scope = "", .key = "q", .description = "quit"}});

    const auto result = help.handle_key(Key::named(KeyCode::kEscape));

    EXPECT_TRUE(result.should_close);
    EXPECT_FALSE(result.action.has_value());
}

}  // namespace
}  // namespace lazytmux::ui::popups
