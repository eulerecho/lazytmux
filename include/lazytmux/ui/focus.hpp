#pragma once

#include <compare>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/// @file
/// @brief Focus ordering for UI panels.

namespace lazytmux::ui {

/// @brief Stable identifier for a focusable panel.
class PanelId {
public:
    explicit PanelId(std::string value);

    [[nodiscard]] std::string_view as_str() const noexcept;

    auto operator<=>(const PanelId&) const = default;
    bool operator==(const PanelId&) const = default;

private:
    std::string value_;
};

/// @brief Ordered focus ring with support for temporarily skipped panels.
class FocusOrder {
public:
    /// @brief Add a panel to the end of the focus ring.
    ///
    /// Duplicate ids are ignored so callers can register panels
    /// idempotently during app setup.
    void add(PanelId id);

    /// @brief Mark an existing panel as skipped or focusable.
    /// @return false when @p id is not present.
    bool skip(const PanelId& id, bool skipped);

    /// @brief Move focus to the next focusable panel, wrapping at the end.
    [[nodiscard]] std::optional<PanelId> next();

    /// @brief Move focus to the previous focusable panel, wrapping at the start.
    [[nodiscard]] std::optional<PanelId> prev();

    /// @brief Focus an existing, unskipped panel directly.
    [[nodiscard]] bool focus(const PanelId& id);

    /// @brief Current focus target, if any panel is focusable.
    [[nodiscard]] std::optional<PanelId> current() const;

private:
    struct Entry {
        PanelId id;
        bool skipped{};
    };

    [[nodiscard]] std::optional<std::size_t> find_index(const PanelId& id) const;
    [[nodiscard]] std::optional<std::size_t> first_focusable() const;
    [[nodiscard]] std::optional<std::size_t> step(int delta) const;
    void repair_current();

    std::vector<Entry> entries_;
    std::optional<std::size_t> current_;
};

}  // namespace lazytmux::ui
