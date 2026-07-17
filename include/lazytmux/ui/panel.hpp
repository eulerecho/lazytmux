#pragma once

#include <lazytmux/error.hpp>
#include <lazytmux/filter.hpp>
#include <lazytmux/ui/keybinds.hpp>
#include <lazytmux/ui/popups/help.hpp>
#include <lazytmux/ui/theme.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ftxui/dom/elements.hpp>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/// @file
/// @brief Shared helpers for panel state machines and rendering.

namespace lazytmux::ui {

template <typename TItem>
struct FilteredItem {
    std::size_t source_index{};
    const TItem* item{};
    std::uint32_t score{};
};

template <typename TId>
class SelectionModel {
public:
    void replace(std::vector<TId> ids) {
        ids_ = std::move(ids);
        if (ids_.empty()) {
            selected_.reset();
            return;
        }
        if (!selected_.has_value() || std::ranges::find(ids_, *selected_) == ids_.end()) {
            selected_ = ids_.front();
        }
    }

    [[nodiscard]] bool empty() const noexcept {
        return ids_.empty();
    }

    [[nodiscard]] std::size_t size() const noexcept {
        return ids_.size();
    }

    [[nodiscard]] const std::optional<TId>& selected() const noexcept {
        return selected_;
    }

    [[nodiscard]] std::size_t selected_index() const noexcept {
        if (!selected_.has_value()) {
            return 0;
        }
        const auto it = std::ranges::find(ids_, *selected_);
        if (it == ids_.end()) {
            return 0;
        }
        return static_cast<std::size_t>(std::distance(ids_.begin(), it));
    }

    [[nodiscard]] bool select(const TId& id) {
        if (std::ranges::find(ids_, id) == ids_.end()) {
            return false;
        }
        selected_ = id;
        return true;
    }

    [[nodiscard]] bool next(bool wrap = true) {
        return move_by(1, wrap);
    }

    [[nodiscard]] bool previous(bool wrap = true) {
        return move_by(-1, wrap);
    }

    [[nodiscard]] bool page(int rows, bool wrap = false) {
        return move_by(rows, wrap);
    }

    [[nodiscard]] bool home() {
        if (ids_.empty()) {
            return false;
        }
        selected_ = ids_.front();
        return true;
    }

    [[nodiscard]] bool end() {
        if (ids_.empty()) {
            return false;
        }
        selected_ = ids_.back();
        return true;
    }

private:
    [[nodiscard]] bool move_by(int delta, bool wrap) {
        if (ids_.empty()) {
            selected_.reset();
            return false;
        }
        if (!selected_.has_value()) {
            selected_ = ids_.front();
            return true;
        }

        const auto size = static_cast<int>(ids_.size());
        auto next_index = static_cast<int>(selected_index()) + delta;
        if (wrap) {
            next_index %= size;
            if (next_index < 0) {
                next_index += size;
            }
        } else {
            next_index = std::clamp(next_index, 0, size - 1);
        }
        selected_ = ids_[static_cast<std::size_t>(next_index)];
        return true;
    }

    std::vector<TId> ids_;
    std::optional<TId> selected_;
};

[[nodiscard]] std::optional<KeyEvent> filter_key_event(const Key& key);
[[nodiscard]] bool apply_filter_key(FilterState& filter, const Key& key);

template <typename TItem, typename TLabel>
[[nodiscard]] std::vector<FilteredItem<TItem>> filtered_items(std::span<const TItem> items,
                                                              const FilterState& filter,
                                                              TLabel label) {
    std::vector<FilteredItem<TItem>> out;
    out.reserve(items.size());

    for (std::size_t i = 0; i < items.size(); ++i) {
        if (filter.buffer().empty()) {
            out.push_back(FilteredItem<TItem>{.source_index = i, .item = &items[i], .score = 0});
            continue;
        }

        auto score = filter.score(std::invoke(label, items[i]));
        if (!score.has_value()) {
            continue;
        }
        out.push_back(FilteredItem<TItem>{.source_index = i, .item = &items[i], .score = *score});
    }
    return out;
}

[[nodiscard]] ftxui::Element render_footer(std::string_view fallback,
                                           const Error* error,
                                           const config::Theme& theme = {});
[[nodiscard]] ftxui::Element render_panel_title(std::string_view title, bool focused);
[[nodiscard]] ftxui::Element render_scrollable_rows(ftxui::Elements rows);
[[nodiscard]] ftxui::Element render_titled_border(
    ftxui::Element title,
    ftxui::Element content,
    std::optional<ftxui::Color> border_color = std::nullopt,
    config::BorderStyle style = config::BorderStyle::kPlain);

class CommandMetadata {
public:
    void add(std::string scope, std::string key, std::string description);
    [[nodiscard]] std::span<const popups::HelpCommand> commands() const noexcept;
    [[nodiscard]] std::vector<popups::HelpCommand> into_commands() &&;

private:
    std::vector<popups::HelpCommand> commands_;
};

}  // namespace lazytmux::ui
