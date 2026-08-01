#pragma once

#include <lazytmux/ui/keybinds.hpp>

#include <ftxui/component/event.hpp>
#include <optional>

/// @file
/// @brief FTXUI event to UI key translation.

namespace lazytmux::ui {

[[nodiscard]] std::optional<Key> key_from_ftxui(const ftxui::Event& event);

/// @brief Translate terminal events while isolating bracketed paste from shortcuts.
/// Paste is delivered atomically at its end marker, capped at 64 KiB. An
/// oversized paste is discarded completely. Custom and mouse events are ignored.
class InputDecoder {
public:
    /// @brief Consume an event; return a key or literal text when available.
    [[nodiscard]] std::optional<Key> decode(const ftxui::Event& event);

private:
    bool pasting_{};
    bool overflow_{};
    std::string paste_;
};

}  // namespace lazytmux::ui
