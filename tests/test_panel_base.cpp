#include <lazytmux/ui/panel.hpp>

#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <vector>

namespace lazytmux::ui {
namespace {

struct Row {
    int id{};
    std::string label;
};

std::string render_to_string(ftxui::Element element, int width = 80, int height = 8) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, std::move(element));
    return screen.ToString();
}

TEST(SelectionModelTest, WrapsNextAndPrevious) {
    SelectionModel<int> selection;
    selection.replace({1, 2, 3});

    EXPECT_EQ(selection.selected(), 1);
    EXPECT_TRUE(selection.previous());
    EXPECT_EQ(selection.selected(), 3);
    EXPECT_TRUE(selection.next());
    EXPECT_EQ(selection.selected(), 1);
}

TEST(SelectionModelTest, ClampsPagingWhenWrapDisabled) {
    SelectionModel<int> selection;
    selection.replace({1, 2, 3});

    EXPECT_TRUE(selection.page(10));
    EXPECT_EQ(selection.selected(), 3);
    EXPECT_TRUE(selection.page(-10));
    EXPECT_EQ(selection.selected(), 1);
}

TEST(SelectionModelTest, EmptyListIsSafe) {
    SelectionModel<int> selection;

    EXPECT_FALSE(selection.next());
    EXPECT_FALSE(selection.previous());
    EXPECT_FALSE(selection.home());
    EXPECT_FALSE(selection.end());
    EXPECT_FALSE(selection.selected().has_value());
}

TEST(PanelFilterTest, AdapterPreservesSourceIdentity) {
    std::vector<Row> rows{
        Row{.id = 10, .label = "dev"},
        Row{.id = 20, .label = "ops"},
        Row{.id = 30, .label = "notes"},
    };
    FilterState filter;
    filter.enter();
    ASSERT_TRUE(filter.handle_key(KeyEvent{.ch = 'o'}));

    const auto filtered = filtered_items<Row>(
        rows, filter, [](const Row& row) { return std::string_view{row.label}; });

    ASSERT_EQ(filtered.size(), 2U);
    EXPECT_EQ(filtered[0].source_index, 1U);
    EXPECT_EQ(filtered[0].item->id, 20);
    EXPECT_EQ(filtered[1].source_index, 2U);
    EXPECT_EQ(filtered[1].item, &rows[2]);
}

TEST(PanelFilterTest, EmptyFilterReturnsAllRows) {
    std::vector<Row> rows{
        Row{.id = 1, .label = "a"},
        Row{.id = 2, .label = "b"},
    };

    const auto filtered = filtered_items<Row>(
        rows, FilterState{}, [](const Row& row) { return std::string_view{row.label}; });

    ASSERT_EQ(filtered.size(), 2U);
    EXPECT_EQ(filtered[0].item, &rows[0]);
    EXPECT_EQ(filtered[1].item, &rows[1]);
}

TEST(PanelRenderTest, FooterShowsErrorWhenPresent) {
    const Error error{ErrorKind::kExternalCommandFailure, "tmux unavailable"};

    const auto rendered = render_to_string(render_footer("ready", &error));

    EXPECT_NE(rendered.find("error: tmux unavailable"), std::string::npos);
    EXPECT_EQ(rendered.find("ready"), std::string::npos);
}

TEST(PanelRenderTest, BorderDoesNotOverwriteTitleColor) {
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(20), ftxui::Dimension::Fixed(5));
    const auto title_color = ftxui::Color::RGB(12, 34, 56);
    const auto border_color = ftxui::Color::RGB(65, 43, 21);
    ftxui::Render(
        screen,
        render_titled_border(
            ftxui::text("Title") | ftxui::color(title_color), ftxui::text("body"), border_color));
    EXPECT_EQ(screen.PixelAt(0, 0).foreground_color, border_color);
    EXPECT_EQ(screen.PixelAt(1, 0).foreground_color, title_color);
}

TEST(PanelRenderTest, SupportsEveryConfiguredBorderStyle) {
    const std::vector<std::pair<config::BorderStyle, std::string>> styles{
        {config::BorderStyle::kPlain, "┌"},
        {config::BorderStyle::kRounded, "╭"},
        {config::BorderStyle::kDouble, "╔"},
        {config::BorderStyle::kThick, "┏"},
        {config::BorderStyle::kQuadrantInside, "▗"},
        {config::BorderStyle::kQuadrantOutside, "▛"},
    };
    for (const auto& [style, corner] : styles) {
        auto screen =
            ftxui::Screen::Create(ftxui::Dimension::Fixed(20), ftxui::Dimension::Fixed(5));
        ftxui::Render(screen,
                      render_titled_border(ftxui::text(""), ftxui::text("body"), {}, style));
        EXPECT_EQ(screen.PixelAt(0, 0).character, corner);
    }
}

TEST(PanelRenderTest, ScrollableRowsKeepFocusedLongRowsLeftAligned) {
    const auto rendered =
        render_to_string(render_scrollable_rows({
                             ftxui::text(">" + std::string(80, 'x')) | ftxui::focus,
                         }),
                         16,
                         4);

    EXPECT_NE(rendered.find(">xxxx"), std::string::npos);
}

TEST(PanelCommandMetadataTest, CollectsHelpCommandsInInputOrder) {
    CommandMetadata metadata;
    metadata.add("sessions", "j", "next session");
    metadata.add("sessions", "k", "previous session");

    ASSERT_EQ(metadata.commands().size(), 2U);
    EXPECT_EQ(metadata.commands()[0].key, "j");
    EXPECT_EQ(metadata.commands()[1].description, "previous session");
}

}  // namespace
}  // namespace lazytmux::ui
