#include <lazytmux/keybinds.hpp>

#include <algorithm>
#include <array>
#include <sstream>

namespace lazytmux::keybinds {
namespace {

Result<ui::KeyChord> parse_chord(const std::string& text) {
    std::istringstream stream{text};
    std::vector<ui::Key> keys;
    std::string token;
    while (stream >> token) {
        bool ctrl = false;
        bool alt = false;
        bool shift = false;
        for (;;) {
            if (token.starts_with("Ctrl-") && !ctrl) {
                ctrl = true;
                token.erase(0, 5);
            } else if (token.starts_with("Alt-") && !alt) {
                alt = true;
                token.erase(0, 4);
            } else if (token.starts_with("Shift-") && !shift) {
                shift = true;
                token.erase(0, 6);
            } else {
                break;
            }
        }
        std::optional<ui::Key> key;
        if (token.size() == 1 && token[0] >= ' ' && token[0] <= '~' && !shift) {
            key = ui::Key::character(token[0], ctrl, alt);
        } else if (token == "Space" && !shift) {
            key = ui::Key::character(' ', ctrl, alt);
        } else if (!ctrl && !alt) {
            const std::map<std::string, ui::KeyCode> named{{"Tab", ui::KeyCode::kTab},
                                                           {"Enter", ui::KeyCode::kEnter},
                                                           {"Esc", ui::KeyCode::kEscape},
                                                           {"Backspace", ui::KeyCode::kBackspace},
                                                           {"Delete", ui::KeyCode::kDelete},
                                                           {"Home", ui::KeyCode::kHome},
                                                           {"End", ui::KeyCode::kEnd},
                                                           {"Up", ui::KeyCode::kArrowUp},
                                                           {"Down", ui::KeyCode::kArrowDown},
                                                           {"Left", ui::KeyCode::kArrowLeft},
                                                           {"Right", ui::KeyCode::kArrowRight},
                                                           {"PageUp", ui::KeyCode::kPageUp},
                                                           {"PageDown", ui::KeyCode::kPageDown}};
            const auto found = named.find(token);
            if (found != named.end() && (!shift || token == "Tab")) {
                key = ui::Key::named(found->second, shift);
            }
        }
        if (!key) {
            return std::unexpected(Error{ErrorKind::kConfig, "Unsupported shortcut: " + text});
        }
        if (ctrl) {
            if (key->ch >= 'A' && key->ch <= 'Z') {
                key->ch = static_cast<char>(key->ch - 'A' + 'a');
            }
            if (!alt && (key->ch == '[' || key->ch == '?')) {
                key =
                    ui::Key::named(key->ch == '[' ? ui::KeyCode::kEscape : ui::KeyCode::kBackspace);
            } else if (key->ch < 'a' || key->ch > 'z') {
                return std::unexpected(
                    Error{ErrorKind::kConfig, "Unsupported control shortcut: " + text});
            } else if (!alt) {
                if (key->ch == 'i') {
                    key = ui::Key::named(ui::KeyCode::kTab);
                } else if (key->ch == 'j' || key->ch == 'm') {
                    key = ui::Key::named(ui::KeyCode::kEnter);
                } else if (key->ch == 'h') {
                    key = ui::Key::named(ui::KeyCode::kBackspace);
                }
            }
        }
        keys.push_back(*key);
    }
    if (keys.empty() || keys.size() > 4) {
        return std::unexpected(
            Error{ErrorKind::kConfig, "Shortcuts must have one to four keys: " + text});
    }
    return ui::KeyChord{std::move(keys)};
}

}  // namespace

std::string binding_id(const BindingSpec& binding) {
    if (const auto* focus = std::get_if<actions::FocusPanel>(&binding.action)) {
        return "app.focus_" + focus->panel_id;
    }
    if (const auto* input = std::get_if<actions::OpenManagementInput>(&binding.action)) {
        const std::array<std::string_view, 4> names{"sessions.new_prompt",
                                                    "sessions.rename_prompt",
                                                    "windows.new_prompt",
                                                    "windows.rename_prompt"};
        return std::string{names[static_cast<std::size_t>(input->operation)]};
    }
    if (const auto* split = std::get_if<actions::SplitSelectedPane>(&binding.action)) {
        return split->direction == tmux::SplitDirection::kVertical ? "panes.split_vertical"
                                                                   : "panes.split_horizontal";
    }
    if (const auto* layout = std::get_if<actions::OpenLayoutPicker>(&binding.action)) {
        const std::array<std::string_view, 5> names{
            "move_picker", "join_picker", "swap_picker", "rotate_picker", "layout_picker"};
        return std::string{binding.scope.as_str()} + "." +
               std::string{names[static_cast<std::size_t>(layout->operation)]};
    }
    return std::string{actions::action_name(binding.action)};
}

Result<KeyMap> configured_keymap(const std::map<std::string, std::string>& overrides) {
    auto specs = default_binding_specs();
    for (const auto& [name, value] : overrides) {
        const auto found = std::ranges::find_if(
            specs, [&](const BindingSpec& spec) { return binding_id(spec) == name; });
        if (found == specs.end()) {
            return std::unexpected(Error{ErrorKind::kConfig, "Unknown keybinding: " + name});
        }
        if (value == "none") {
            specs.erase(found);
            continue;
        }
        auto chord = parse_chord(value);
        if (!chord) {
            return std::unexpected(std::move(chord).error());
        }
        found->chord = std::move(*chord);
    }
    for (std::size_t i = 0; i < specs.size(); ++i) {
        for (std::size_t j = i + 1; j < specs.size(); ++j) {
            if (specs[i].scope != specs[j].scope && !specs[i].scope.is_global() &&
                !specs[j].scope.is_global()) {
                continue;
            }
            const auto lhs = specs[i].chord.keys();
            const auto rhs = specs[j].chord.keys();
            const auto size = std::min(lhs.size(), rhs.size());
            if (std::ranges::equal(lhs.first(size), rhs.first(size))) {
                return std::unexpected(Error{ErrorKind::kConfig,
                                             "Shortcut conflict between " + binding_id(specs[i]) +
                                                 " (" + chord_label(specs[i].chord) + ") and " +
                                                 binding_id(specs[j]) + " (" +
                                                 chord_label(specs[j].chord) + ")"});
            }
        }
    }
    KeyMap keymap;
    (void)register_bindings(keymap, specs);
    return keymap;
}

}  // namespace lazytmux::keybinds
