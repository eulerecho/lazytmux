#pragma once

#include <lazytmux/actions.hpp>
#include <lazytmux/ui/keybinds.hpp>
#include <lazytmux/ui/popups/help.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

/// @file
/// @brief Application keybindings backed by shared help metadata.

namespace lazytmux::keybinds {

struct BindingSpec {
    ui::KeyScope scope;
    ui::KeyChord chord;
    actions::Action action;
    std::string description;
};

struct Binding {
    ui::KeyScope scope;
    ui::KeyChord chord;
    actions::Action action;
    std::string description;
};

class KeyMap {
public:
    explicit KeyMap(std::int64_t chord_timeout_ms = 1000);

    /// @brief Bind one chord. Empty chords, empty descriptions, and duplicate
    /// scope/chord pairs are rejected.
    bool bind(ui::KeyScope scope,
              ui::KeyChord chord,
              actions::Action action,
              std::string description);
    bool bind(BindingSpec spec);

    /// @brief Handle one key in @p scope and return a completed action, if any.
    [[nodiscard]] std::optional<actions::Action> handle_key(const ui::KeyScope& scope,
                                                            const ui::Key& key,
                                                            std::int64_t now_ms);

    void reset_pending();
    /// @brief Whether a chord prefix has consumed input and awaits another key.
    [[nodiscard]] bool awaiting_chord() const noexcept;

    [[nodiscard]] std::span<const Binding> bindings() const noexcept;
    [[nodiscard]] std::vector<ui::popups::HelpCommand> help_commands() const;

private:
    [[nodiscard]] bool has_duplicate(const ui::KeyScope& scope, const ui::KeyChord& chord) const;
    [[nodiscard]] std::optional<actions::Action> exact_match(const ui::KeyScope& scope) const;
    [[nodiscard]] bool has_prefix(const ui::KeyScope& scope) const;
    [[nodiscard]] bool pending_matches(std::span<const ui::Key> keys) const;
    [[nodiscard]] bool pending_is_prefix_of(std::span<const ui::Key> keys) const;
    [[nodiscard]] std::optional<actions::Action> resolve_pending(const ui::KeyScope& scope) const;
    [[nodiscard]] bool pending_timed_out(std::int64_t now_ms) const;
    [[nodiscard]] std::optional<actions::Action> restart_with(const ui::KeyScope& scope,
                                                              const ui::Key& key,
                                                              std::int64_t now_ms);

    std::vector<Binding> bindings_;
    std::vector<ui::Key> pending_;
    std::optional<std::int64_t> pending_started_ms_;
    std::int64_t chord_timeout_ms_;
};

[[nodiscard]] std::vector<BindingSpec> default_binding_specs();
[[nodiscard]] bool register_bindings(KeyMap& keymap, std::span<const BindingSpec> specs);
[[nodiscard]] KeyMap default_keymap();

/// @brief Stable configuration identifier for one default binding.
[[nodiscard]] std::string binding_id(const BindingSpec& binding);
/// @brief Apply overrides and reject unknown names, unsupported keys, and conflicting prefixes.
/// @return A complete keymap, or an error suitable for a startup warning.
[[nodiscard]] Result<KeyMap> configured_keymap(const std::map<std::string, std::string>& overrides);

[[nodiscard]] std::string key_label(const ui::Key& key);
[[nodiscard]] std::string chord_label(const ui::KeyChord& chord);

}  // namespace lazytmux::keybinds
