#include <lazytmux/ansi.hpp>

#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <string>

namespace lazytmux::ansi {
namespace {

std::string render_to_string(ftxui::Element element, int width = 80, int height = 8) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, std::move(element));
    return screen.ToString();
}

TEST(AnsiTest, ParsesResetAndForegroundColorSpans) {
    const auto lines = parse("plain \x1b[31mred\x1b[0m plain");

    ASSERT_EQ(lines.size(), 1U);
    ASSERT_EQ(lines[0].spans.size(), 3U);
    EXPECT_EQ(lines[0].spans[0].text, "plain ");
    EXPECT_FALSE(lines[0].spans[0].style.foreground.has_value());
    EXPECT_EQ(lines[0].spans[1].text, "red");
    EXPECT_EQ(lines[0].spans[1].style.foreground, to_ftxui_color(BasicColor::kRed));
    EXPECT_EQ(lines[0].spans[2].text, " plain");
    EXPECT_FALSE(lines[0].spans[2].style.foreground.has_value());
}

TEST(AnsiTest, ParsesNestedBoldForegroundAndBackground) {
    const auto lines = parse("\x1b[1;31mred \x1b[44mbluebg\x1b[39m defaultfg\x1b[0m reset");

    ASSERT_EQ(lines.size(), 1U);
    ASSERT_EQ(lines[0].spans.size(), 4U);
    EXPECT_TRUE(lines[0].spans[0].style.bold);
    EXPECT_EQ(lines[0].spans[0].style.foreground, to_ftxui_color(BasicColor::kRed));
    EXPECT_EQ(lines[0].spans[1].style.foreground, to_ftxui_color(BasicColor::kRed));
    EXPECT_EQ(lines[0].spans[1].style.background, to_ftxui_color(BasicColor::kBlue));
    EXPECT_FALSE(lines[0].spans[2].style.foreground.has_value());
    EXPECT_EQ(lines[0].spans[2].style.background, to_ftxui_color(BasicColor::kBlue));
    EXPECT_FALSE(lines[0].spans[3].style.bold);
    EXPECT_FALSE(lines[0].spans[3].style.background.has_value());
}

TEST(AnsiTest, SupportsBrightColors) {
    const auto lines = parse("\x1b[92;101mbright");

    ASSERT_EQ(lines.size(), 1U);
    ASSERT_EQ(lines[0].spans.size(), 1U);
    EXPECT_EQ(lines[0].spans[0].style.foreground, to_ftxui_color(BasicColor::kBrightGreen));
    EXPECT_EQ(lines[0].spans[0].style.background, to_ftxui_color(BasicColor::kBrightRed));
}

TEST(AnsiTest, SupportsPaletteAndTrueColorSequences) {
    const auto lines = parse("\x1b[38;5;2mindexed \x1b[48;2;74;34;29mtruecolor\x1b[0m reset");

    ASSERT_EQ(lines.size(), 1U);
    ASSERT_EQ(lines[0].spans.size(), 3U);
    EXPECT_EQ(lines[0].spans[0].style.foreground,
              ftxui::Color{static_cast<ftxui::Color::Palette256>(2)});
    EXPECT_FALSE(lines[0].spans[0].style.background.has_value());
    EXPECT_EQ(lines[0].spans[1].style.foreground,
              ftxui::Color{static_cast<ftxui::Color::Palette256>(2)});
    EXPECT_EQ(lines[0].spans[1].style.background, ftxui::Color::RGB(74, 34, 29));
    EXPECT_FALSE(lines[0].spans[2].style.foreground.has_value());
    EXPECT_FALSE(lines[0].spans[2].style.background.has_value());
}

TEST(AnsiTest, NewlineAndCarriageReturnProduceTerminalLikeRows) {
    const auto lines = parse("old\rnew\nnext");

    ASSERT_EQ(lines.size(), 2U);
    ASSERT_EQ(lines[0].spans.size(), 1U);
    ASSERT_EQ(lines[1].spans.size(), 1U);
    EXPECT_EQ(lines[0].spans[0].text, "new");
    EXPECT_EQ(lines[1].spans[0].text, "next");
}

TEST(AnsiTest, RenderSmokeKeepsTextVisible) {
    const auto rendered = render_to_string(render("\x1b[1;32mok\x1b[0m plain"));

    EXPECT_NE(rendered.find("ok"), std::string::npos);
    EXPECT_NE(rendered.find("plain"), std::string::npos);
}

}  // namespace
}  // namespace lazytmux::ansi
