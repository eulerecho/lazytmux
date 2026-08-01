#pragma once

#include <lazytmux/ui/action.hpp>

#include <compare>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/// @file
/// @brief Key model and scoped keybinding lookup.

namespace lazytmux::ui {

enum class KeyCode {
    kChar,
    /// @brief Literal Unicode or pasted text, never a shortcut chord.
    kText,
    kTab,
    kEnter,
    kEscape,
    kBackspace,
    kDelete,
    kPageUp,
    kPageDown,
    kHome,
    kEnd,
    kArrowUp,
    kArrowDown,
    kArrowLeft,
    kArrowRight,
};

struct Key {
    KeyCode code{KeyCode::kChar};
    char ch{};
    bool ctrl{};
    bool alt{};
    bool shift{};
    /// @brief Literal payload when code is kText.
    std::string text{};

    [[nodiscard]] static Key character(char value, bool ctrl = false, bool alt = false);
    [[nodiscard]] static Key named(KeyCode code, bool shift = false);
    /// @brief Construct literal text input, including single-character pastes.
    [[nodiscard]] static Key literal(std::string value);

    auto operator<=>(const Key&) const = default;
    bool operator==(const Key&) const = default;
};

class KeyChord {
public:
    KeyChord() = default;
    explicit KeyChord(std::vector<Key> keys);

    [[nodiscard]] static KeyChord single(Key key);
    [[nodiscard]] static KeyChord sequence(std::initializer_list<Key> keys);

    [[nodiscard]] std::span<const Key> keys() const noexcept;
    [[nodiscard]] bool empty() const noexcept;

    bool operator==(const KeyChord&) const = default;

private:
    std::vector<Key> keys_;
};

class KeyScope {
public:
    explicit KeyScope(std::string name);

    [[nodiscard]] static KeyScope global();

    [[nodiscard]] bool is_global() const noexcept;
    [[nodiscard]] std::string_view as_str() const noexcept;

    auto operator<=>(const KeyScope&) const = default;
    bool operator==(const KeyScope&) const = default;

private:
    std::string name_;
};

class KeyMap {
public:
    explicit KeyMap(std::int64_t chord_timeout_ms = 1000);

    /// @brief Bind a chord in a scope.
    /// @return false for an empty chord or duplicate scope/chord pair.
    bool bind(KeyScope scope, KeyChord chord, Action action);

    /// @brief Handle one key in @p scope and return a completed action, if any.
    [[nodiscard]] std::optional<Action> handle_key(const KeyScope& scope,
                                                   const Key& key,
                                                   std::int64_t now_ms);

    void reset_pending();

private:
    struct Binding {
        KeyScope scope;
        KeyChord chord;
        Action action;
    };

    [[nodiscard]] bool has_duplicate(const KeyScope& scope, const KeyChord& chord) const;
    [[nodiscard]] std::optional<Action> exact_match(const KeyScope& scope) const;
    [[nodiscard]] bool has_prefix(const KeyScope& scope) const;
    [[nodiscard]] bool pending_matches(std::span<const Key> keys) const;
    [[nodiscard]] bool pending_is_prefix_of(std::span<const Key> keys) const;
    [[nodiscard]] std::optional<Action> resolve_pending(const KeyScope& scope) const;
    [[nodiscard]] bool pending_timed_out(std::int64_t now_ms) const;
    [[nodiscard]] std::optional<Action> restart_with(const KeyScope& scope,
                                                     const Key& key,
                                                     std::int64_t now_ms);

    std::vector<Binding> bindings_;
    std::vector<Key> pending_;
    std::optional<std::int64_t> pending_started_ms_;
    std::int64_t chord_timeout_ms_;
};

}  // namespace lazytmux::ui
