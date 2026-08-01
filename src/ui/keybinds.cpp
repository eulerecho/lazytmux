#include <lazytmux/ui/keybinds.hpp>

#include <algorithm>
#include <utility>

namespace lazytmux::ui {

Key Key::character(char value, bool ctrl, bool alt) {
    return Key{.code = KeyCode::kChar, .ch = value, .ctrl = ctrl, .alt = alt};
}

Key Key::named(KeyCode code, bool shift) {
    return Key{.code = code, .shift = shift};
}

Key Key::literal(std::string value) {
    return Key{.code = KeyCode::kText, .text = std::move(value)};
}

KeyChord::KeyChord(std::vector<Key> keys) : keys_(std::move(keys)) {}

KeyChord KeyChord::single(Key key) {
    return KeyChord{std::vector<Key>{key}};
}

KeyChord KeyChord::sequence(std::initializer_list<Key> keys) {
    return KeyChord{std::vector<Key>{keys.begin(), keys.end()}};
}

std::span<const Key> KeyChord::keys() const noexcept {
    return keys_;
}

bool KeyChord::empty() const noexcept {
    return keys_.empty();
}

KeyScope::KeyScope(std::string name) : name_(std::move(name)) {}

KeyScope KeyScope::global() {
    return KeyScope{""};
}

bool KeyScope::is_global() const noexcept {
    return name_.empty();
}

std::string_view KeyScope::as_str() const noexcept {
    return name_;
}

KeyMap::KeyMap(std::int64_t chord_timeout_ms) : chord_timeout_ms_(chord_timeout_ms) {}

bool KeyMap::bind(KeyScope scope, KeyChord chord, Action action) {
    if (chord.empty() || has_duplicate(scope, chord)) {
        return false;
    }
    bindings_.push_back(
        Binding{.scope = std::move(scope), .chord = std::move(chord), .action = std::move(action)});
    return true;
}

std::optional<Action> KeyMap::handle_key(const KeyScope& scope,
                                         const Key& key,
                                         std::int64_t now_ms) {
    if (key.code == KeyCode::kText) {
        reset_pending();
        return std::nullopt;
    }
    if (pending_timed_out(now_ms)) {
        reset_pending();
    }

    pending_.push_back(key);
    if (!pending_started_ms_.has_value()) {
        pending_started_ms_ = now_ms;
    }

    auto resolved = resolve_pending(scope);
    if (resolved.has_value()) {
        reset_pending();
        return resolved;
    }
    if (has_prefix(scope) || has_prefix(KeyScope::global())) {
        return std::nullopt;
    }
    return restart_with(scope, key, now_ms);
}

void KeyMap::reset_pending() {
    pending_.clear();
    pending_started_ms_.reset();
}

bool KeyMap::has_duplicate(const KeyScope& scope, const KeyChord& chord) const {
    return std::ranges::any_of(bindings_, [&](const Binding& binding) {
        return binding.scope == scope && binding.chord == chord;
    });
}

std::optional<Action> KeyMap::exact_match(const KeyScope& scope) const {
    const auto it = std::ranges::find_if(bindings_, [&](const Binding& binding) {
        return binding.scope == scope && pending_matches(binding.chord.keys());
    });
    if (it == bindings_.end()) {
        return std::nullopt;
    }
    return it->action;
}

bool KeyMap::has_prefix(const KeyScope& scope) const {
    return std::ranges::any_of(bindings_, [&](const Binding& binding) {
        return binding.scope == scope && pending_is_prefix_of(binding.chord.keys());
    });
}

bool KeyMap::pending_matches(std::span<const Key> keys) const {
    return pending_.size() == keys.size() && std::ranges::equal(pending_, keys);
}

bool KeyMap::pending_is_prefix_of(std::span<const Key> keys) const {
    return pending_.size() < keys.size() &&
           std::ranges::equal(pending_, keys.first(pending_.size()));
}

std::optional<Action> KeyMap::resolve_pending(const KeyScope& scope) const {
    if (auto scoped = exact_match(scope); scoped.has_value()) {
        return scoped;
    }
    if (has_prefix(scope)) {
        return std::nullopt;
    }
    return exact_match(KeyScope::global());
}

bool KeyMap::pending_timed_out(std::int64_t now_ms) const {
    return pending_started_ms_.has_value() && now_ms - *pending_started_ms_ > chord_timeout_ms_;
}

std::optional<Action> KeyMap::restart_with(const KeyScope& scope,
                                           const Key& key,
                                           std::int64_t now_ms) {
    reset_pending();
    pending_.push_back(key);
    pending_started_ms_ = now_ms;

    auto resolved = resolve_pending(scope);
    if (resolved.has_value()) {
        reset_pending();
        return resolved;
    }
    if (!has_prefix(scope) && !has_prefix(KeyScope::global())) {
        reset_pending();
    }
    return std::nullopt;
}

}  // namespace lazytmux::ui
