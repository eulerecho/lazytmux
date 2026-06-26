#pragma once

#include <ftxui/dom/elements.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/// @file
/// @brief Minimal ANSI SGR parser for captured pane text.

namespace lazytmux::ansi {

enum class BasicColor {
    kBlack,
    kRed,
    kGreen,
    kYellow,
    kBlue,
    kMagenta,
    kCyan,
    kWhite,
    kBrightBlack,
    kBrightRed,
    kBrightGreen,
    kBrightYellow,
    kBrightBlue,
    kBrightMagenta,
    kBrightCyan,
    kBrightWhite,
};

struct Style {
    bool bold{};
    std::optional<ftxui::Color> foreground;
    std::optional<ftxui::Color> background;

    bool operator==(const Style&) const = default;
};

struct Span {
    std::string text;
    Style style;

    bool operator==(const Span&) const = default;
};

struct Line {
    std::vector<Span> spans;

    bool operator==(const Line&) const = default;
};

[[nodiscard]] std::vector<Line> parse(std::string_view input);
[[nodiscard]] ftxui::Color to_ftxui_color(BasicColor color) noexcept;
[[nodiscard]] ftxui::Element render(std::string_view input);

}  // namespace lazytmux::ansi
