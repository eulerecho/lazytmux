#pragma once

#include <lazytmux/filter.hpp>
#include <lazytmux/text.hpp>
#include <lazytmux/ui/action.hpp>
#include <lazytmux/ui/popup.hpp>

#include <algorithm>
#include <cstddef>
#include <ftxui/dom/elements.hpp>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/// @file
/// @brief Filterable typed list-picker popup.

namespace lazytmux::ui::popups {

template <typename T>
struct Choice {
    std::string id;
    T value;
    std::string label;
    std::string description;
    bool enabled{true};
};

enum class FilterMode {
    kDisabled,
    kEnabled,
    /// @brief Smart-case fuzzy matching, ordered by match score.
    kFuzzy,
};

template <typename T>
struct ListPickerPopupConfig {
    PopupConfig popup;
    std::vector<Choice<T>> choices;
    FilterMode filter_mode{FilterMode::kDisabled};
    std::string empty_text{"No matches"};
    std::function<Action(const T&)> submit;
};

template <typename T>
class ListPickerPopup {
public:
    explicit ListPickerPopup(ListPickerPopupConfig<T> config)
        : state_(std::move(config.popup)),
          choices_(std::move(config.choices)),
          filter_mode_(config.filter_mode),
          empty_text_(std::move(config.empty_text)),
          submit_(std::move(config.submit)) {
        rebuild_visible();
    }

    [[nodiscard]] const std::string& id() const noexcept {
        return state_.id();
    }

    [[nodiscard]] bool closed() const noexcept {
        return state_.closed();
    }

    [[nodiscard]] const std::string& filter() const noexcept {
        return filter_;
    }

    [[nodiscard]] std::vector<std::string> visible_labels() const {
        std::vector<std::string> labels;
        labels.reserve(visible_.size());
        for (const auto index : visible_) {
            labels.push_back(choices_[index].label);
        }
        return labels;
    }

    [[nodiscard]] std::optional<std::string> selected_label() const {
        if (!selected_visible_.has_value()) {
            return std::nullopt;
        }
        return choices_[visible_[*selected_visible_]].label;
    }

    /// @brief Copy the selected enabled value, or return empty when there is no selection.
    [[nodiscard]] std::optional<T> selected_value() const {
        if (!selected_visible_) {
            return std::nullopt;
        }
        return choices_[visible_[*selected_visible_]].value;
    }

    /// @brief Refresh choices while retaining the filter and selected stable choice id.
    void replace_choices(std::vector<Choice<T>> choices) {
        std::optional<std::string> selected;
        if (selected_visible_) {
            selected = choices_[visible_[*selected_visible_]].id;
        }
        choices_ = std::move(choices);
        rebuild_visible();
        if (selected) {
            for (std::size_t i = 0; i < visible_.size(); ++i) {
                if (choices_[visible_[i]].id == *selected && choices_[visible_[i]].enabled) {
                    selected_visible_ = i;
                    break;
                }
            }
        }
    }

    [[nodiscard]] PopupResult handle_key(const Key& key) {
        if (closed()) {
            return PopupResult::handled_only();
        }
        if (auto common = state_.handle_common_key(key); common.handled) {
            return common;
        }

        if (key == Key::named(KeyCode::kArrowUp)) {
            move_selection(-1);
            return PopupResult::handled_only();
        }
        if (key == Key::named(KeyCode::kArrowDown)) {
            move_selection(1);
            return PopupResult::handled_only();
        }
        if (key == Key::named(KeyCode::kPageUp)) {
            move_selection(-5);
            return PopupResult::handled_only();
        }
        if (key == Key::named(KeyCode::kPageDown)) {
            move_selection(5);
            return PopupResult::handled_only();
        }
        if (key == Key::named(KeyCode::kHome)) {
            select_first_enabled();
            return PopupResult::handled_only();
        }
        if (key == Key::named(KeyCode::kEnd)) {
            select_last_enabled();
            return PopupResult::handled_only();
        }
        if (key == Key::named(KeyCode::kEnter)) {
            return submit_selected();
        }
        if (filter_mode_ != FilterMode::kDisabled && key == Key::named(KeyCode::kBackspace)) {
            if (!filter_.empty()) {
                filter_.erase(text::previous(filter_, filter_.size()));
                rebuild_visible();
            }
            return PopupResult::handled_only();
        }
        if (filter_mode_ != FilterMode::kDisabled && key == Key::character('u', true)) {
            filter_.clear();
            rebuild_visible();
            return PopupResult::handled_only();
        }
        if (filter_mode_ != FilterMode::kDisabled && key.code == KeyCode::kText) {
            filter_ += text::single_line(key.text);
            rebuild_visible();
            return PopupResult::handled_only();
        }
        if (filter_mode_ != FilterMode::kDisabled && key.code == KeyCode::kChar && !key.ctrl &&
            !key.alt && key.ch != '\0') {
            filter_ += text::single_line(std::string_view{&key.ch, 1});
            rebuild_visible();
            return PopupResult::handled_only();
        }
        return PopupResult::unhandled();
    }

    [[nodiscard]] ftxui::Element render(bool focused) const {
        std::vector<ftxui::Element> rows;
        if (visible_.empty()) {
            rows.push_back(ftxui::text(empty_text_));
        } else {
            for (std::size_t visible_index = 0; visible_index < visible_.size(); ++visible_index) {
                const auto& choice = choices_[visible_[visible_index]];
                std::string line = choice.label;
                if (!choice.description.empty()) {
                    line += "  " + choice.description;
                }
                if (!choice.enabled) {
                    line += "  disabled";
                }
                auto row = ftxui::text(line);
                if (selected_visible_.has_value() && *selected_visible_ == visible_index) {
                    row = row | ftxui::inverted | ftxui::focus;
                }
                rows.push_back(std::move(row));
            }
        }
        return state_.render_frame(
            ftxui::vbox({
                ftxui::text(filter_mode_ != FilterMode::kDisabled ? "Filter: " + filter_ : ""),
                ftxui::separator(),
                ftxui::vbox(std::move(rows)) | ftxui::yframe | ftxui::flex,
            }),
            focused);
    }

private:
    [[nodiscard]] bool matches_filter(const Choice<T>& choice) const {
        if (filter_.empty()) {
            return true;
        }
        return choice.label.find(filter_) != std::string::npos ||
               choice.description.find(filter_) != std::string::npos ||
               choice.id.find(filter_) != std::string::npos;
    }

    void rebuild_visible() {
        visible_.clear();
        FilterState fuzzy;
        fuzzy.enter();
        (void)fuzzy.insert_text(filter_);
        std::vector<std::uint32_t> scores(choices_.size());
        for (std::size_t i = 0; i < choices_.size(); ++i) {
            if (filter_mode_ == FilterMode::kFuzzy && !filter_.empty()) {
                auto score = fuzzy.score(choices_[i].label + " " + choices_[i].description + " " +
                                         choices_[i].id);
                if (score) {
                    visible_.push_back(i);
                    scores[i] = *score;
                }
                continue;
            }
            if (matches_filter(choices_[i])) {
                visible_.push_back(i);
            }
        }
        if (filter_mode_ == FilterMode::kFuzzy && !filter_.empty()) {
            std::ranges::stable_sort(visible_,
                                     [&](auto lhs, auto rhs) { return scores[lhs] > scores[rhs]; });
        }
        select_first_enabled();
    }

    void move_selection(int delta) {
        if (visible_.empty()) {
            selected_visible_.reset();
            return;
        }
        if (!selected_visible_.has_value()) {
            select_first_enabled();
            return;
        }

        const auto visible_size = static_cast<int>(visible_.size());
        auto candidate = static_cast<int>(*selected_visible_);
        const int step = delta < 0 ? -1 : 1;
        const int moves = delta < 0 ? -delta : delta;
        for (int moved = 0; moved < moves; ++moved) {
            int next = candidate;
            do {
                next += step;
                if (next < 0 || next >= visible_size) {
                    break;
                }
            } while (!choices_[visible_[static_cast<std::size_t>(next)]].enabled);
            if (next < 0 || next >= visible_size) {
                break;
            }
            candidate = next;
        }
        selected_visible_ = static_cast<std::size_t>(candidate);
    }

    void select_first_enabled() {
        const auto it = std::ranges::find_if(
            visible_, [&](std::size_t index) { return choices_[index].enabled; });
        if (it == visible_.end()) {
            selected_visible_.reset();
            return;
        }
        selected_visible_ = static_cast<std::size_t>(std::distance(visible_.begin(), it));
    }

    void select_last_enabled() {
        for (std::size_t pos = visible_.size(); pos > 0; --pos) {
            if (choices_[visible_[pos - 1]].enabled) {
                selected_visible_ = pos - 1;
                return;
            }
        }
        selected_visible_.reset();
    }

    [[nodiscard]] PopupResult submit_selected() {
        if (!selected_visible_.has_value()) {
            return PopupResult::handled_only();
        }
        const auto& choice = choices_[visible_[*selected_visible_]];
        if (!choice.enabled) {
            return PopupResult::handled_only();
        }
        return state_.submit(submit_(choice.value));
    }

    PopupState state_;
    std::vector<Choice<T>> choices_;
    FilterMode filter_mode_{FilterMode::kDisabled};
    std::string empty_text_;
    std::function<Action(const T&)> submit_;
    std::string filter_;
    std::vector<std::size_t> visible_;
    std::optional<std::size_t> selected_visible_;
};

}  // namespace lazytmux::ui::popups
