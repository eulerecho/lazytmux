#pragma once

#include <lazytmux/ui/popup.hpp>

#include <cstddef>
#include <ftxui/dom/elements.hpp>
#include <string>
#include <vector>

/// @file
/// @brief Scrollable help popup built from command metadata.

namespace lazytmux::ui::popups {

struct HelpCommand {
    std::string scope;
    std::string key;
    std::string description;
};

struct HelpPopupConfig {
    PopupConfig popup;
    std::vector<HelpCommand> commands;
    std::string empty_text{"No commands"};
    std::size_t visible_rows{8};
};

class HelpPopup {
public:
    explicit HelpPopup(HelpPopupConfig config);

    [[nodiscard]] const std::string& id() const noexcept;
    [[nodiscard]] bool closed() const noexcept;
    [[nodiscard]] std::size_t scroll_offset() const noexcept;
    [[nodiscard]] const std::vector<HelpCommand>& commands() const noexcept;

    [[nodiscard]] PopupResult handle_key(const Key& key);
    [[nodiscard]] ftxui::Element render(bool focused) const;

private:
    struct Row {
        bool group{};
        std::string scope;
        std::string key;
        std::string description;
    };

    [[nodiscard]] std::vector<Row> rows() const;
    [[nodiscard]] std::size_t max_scroll_offset() const;
    void scroll_by(int delta);
    void clamp_scroll();

    PopupState state_;
    std::vector<HelpCommand> commands_;
    std::string empty_text_;
    std::size_t visible_rows_{8};
    std::size_t scroll_offset_{};
};

}  // namespace lazytmux::ui::popups
