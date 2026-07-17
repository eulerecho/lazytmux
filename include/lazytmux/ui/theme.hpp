#pragma once

#include <lazytmux/config.hpp>

#include <ftxui/screen/color.hpp>

namespace lazytmux::ui {

/// @brief Convert a configured RGB value to an FTXUI color.
[[nodiscard]] inline ftxui::Color theme_color(Rgb value) {
    return ftxui::Color::RGB(value.r, value.g, value.b);
}

}  // namespace lazytmux::ui
