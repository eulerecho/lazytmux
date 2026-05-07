#pragma once

#include <lazytmux/ui/keybinds.hpp>

#include <ftxui/component/event.hpp>
#include <optional>

/// @file
/// @brief FTXUI event to UI key translation.

namespace lazytmux::ui {

[[nodiscard]] std::optional<Key> key_from_ftxui(const ftxui::Event& event);

}  // namespace lazytmux::ui
