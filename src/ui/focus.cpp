#include <lazytmux/ui/focus.hpp>

#include <algorithm>
#include <iterator>
#include <utility>

namespace lazytmux::ui {

PanelId::PanelId(std::string value) : value_(std::move(value)) {}

std::string_view PanelId::as_str() const noexcept {
    return value_;
}

void FocusOrder::add(PanelId id) {
    if (find_index(id).has_value()) {
        return;
    }
    entries_.push_back(Entry{.id = std::move(id), .skipped = false});
    repair_current();
}

bool FocusOrder::skip(const PanelId& id, bool skipped) {
    const auto index = find_index(id);
    if (!index.has_value()) {
        return false;
    }
    entries_[*index].skipped = skipped;
    repair_current();
    return true;
}

std::optional<PanelId> FocusOrder::next() {
    current_ = step(1);
    return current();
}

std::optional<PanelId> FocusOrder::prev() {
    current_ = step(-1);
    return current();
}

bool FocusOrder::focus(const PanelId& id) {
    const auto index = find_index(id);
    if (!index.has_value() || entries_[*index].skipped) {
        return false;
    }
    current_ = *index;
    return true;
}

std::optional<PanelId> FocusOrder::current() const {
    if (!current_.has_value() || *current_ >= entries_.size() || entries_[*current_].skipped) {
        return std::nullopt;
    }
    return entries_[*current_].id;
}

std::optional<std::size_t> FocusOrder::find_index(const PanelId& id) const {
    const auto it =
        std::ranges::find_if(entries_, [&](const Entry& entry) { return entry.id == id; });
    if (it == entries_.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(std::distance(entries_.begin(), it));
}

std::optional<std::size_t> FocusOrder::first_focusable() const {
    const auto it =
        std::ranges::find_if(entries_, [](const Entry& entry) { return !entry.skipped; });
    if (it == entries_.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(std::distance(entries_.begin(), it));
}

std::optional<std::size_t> FocusOrder::step(int delta) const {
    if (entries_.empty()) {
        return std::nullopt;
    }

    const auto size = static_cast<int>(entries_.size());
    const auto start = current_.has_value() ? static_cast<int>(*current_) : 0;
    for (int offset = 1; offset <= size; ++offset) {
        const auto candidate = static_cast<std::size_t>((start + (delta * offset) + size) % size);
        if (!entries_[candidate].skipped) {
            return candidate;
        }
    }
    return std::nullopt;
}

void FocusOrder::repair_current() {
    if (current().has_value()) {
        return;
    }
    current_ = first_focusable();
}

}  // namespace lazytmux::ui
