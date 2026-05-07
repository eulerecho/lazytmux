#include <lazytmux/ui/focus.hpp>

#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace lazytmux::ui {
namespace {

PanelId panel(std::string value) {
    return PanelId{std::move(value)};
}

void expect_panel(const std::optional<PanelId>& id, std::string_view expected) {
    ASSERT_TRUE(id.has_value());
    EXPECT_EQ(id->as_str(), expected);
}

TEST(FocusOrderTest, EmptyOrderHasNoFocus) {
    FocusOrder focus;

    EXPECT_FALSE(focus.current().has_value());
    EXPECT_FALSE(focus.next().has_value());
    EXPECT_FALSE(focus.prev().has_value());
}

TEST(FocusOrderTest, FirstAddedPanelReceivesFocus) {
    FocusOrder focus;

    focus.add(panel("sessions"));

    expect_panel(focus.current(), "sessions");
}

TEST(FocusOrderTest, NextAndPrevWrap) {
    FocusOrder focus;
    focus.add(panel("sessions"));
    focus.add(panel("details"));
    focus.add(panel("preview"));

    expect_panel(focus.next(), "details");
    expect_panel(focus.next(), "preview");
    expect_panel(focus.next(), "sessions");
    expect_panel(focus.prev(), "preview");
}

TEST(FocusOrderTest, SkippedPanelsAreNotSelected) {
    FocusOrder focus;
    focus.add(panel("sessions"));
    focus.add(panel("details"));
    focus.add(panel("preview"));

    EXPECT_TRUE(focus.skip(panel("details"), true));

    expect_panel(focus.next(), "preview");
    expect_panel(focus.next(), "sessions");
}

TEST(FocusOrderTest, DirectFocusFailsForUnknownOrSkippedPanel) {
    FocusOrder focus;
    focus.add(panel("sessions"));
    focus.add(panel("details"));
    EXPECT_TRUE(focus.skip(panel("details"), true));

    EXPECT_FALSE(focus.focus(panel("missing")));
    EXPECT_FALSE(focus.focus(panel("details")));
    expect_panel(focus.current(), "sessions");
}

TEST(FocusOrderTest, RemovingSkipMakesPanelFocusableAgain) {
    FocusOrder focus;
    focus.add(panel("sessions"));
    focus.add(panel("details"));

    EXPECT_TRUE(focus.skip(panel("details"), true));
    EXPECT_FALSE(focus.focus(panel("details")));

    EXPECT_TRUE(focus.skip(panel("details"), false));
    EXPECT_TRUE(focus.focus(panel("details")));
    expect_panel(focus.current(), "details");
}

TEST(FocusOrderTest, SkippingCurrentFocusRepairsToNextFocusablePanel) {
    FocusOrder focus;
    focus.add(panel("sessions"));
    focus.add(panel("details"));

    EXPECT_TRUE(focus.skip(panel("sessions"), true));

    expect_panel(focus.current(), "details");
}

TEST(FocusOrderTest, DuplicateAddIsIgnored) {
    FocusOrder focus;
    focus.add(panel("sessions"));
    focus.add(panel("sessions"));

    expect_panel(focus.next(), "sessions");
}

}  // namespace
}  // namespace lazytmux::ui
