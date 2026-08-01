#include <lazytmux/keybinds.hpp>

#include <algorithm>
#include <utility>

namespace lazytmux::keybinds {
using actions::InputOperation;
using actions::OpenManagementInput;
namespace {

using actions::AttachSelectedSession;
using actions::BreakSelectedPane;
using actions::DeleteSelectedSnapshot;
using actions::FocusFilter;
using actions::FocusNext;
using actions::FocusPanel;
using actions::FocusPrevious;
using actions::KillSelectedPane;
using actions::KillSelectedSession;
using actions::KillSelectedWindow;
using actions::OpenHelp;
using actions::OpenTemplatePicker;
using actions::Quit;
using actions::Refresh;
using actions::RestoreSelectedSnapshot;
using actions::SplitSelectedPane;
using actions::SwitchSelectedPane;
using actions::SwitchSelectedSession;
using actions::SwitchSelectedWindow;
using actions::ToggleSelectedPaneZoom;
using ui::Key;
using ui::KeyChord;
using ui::KeyCode;
using ui::KeyScope;

BindingSpec binding(KeyScope scope,
                    KeyChord chord,
                    actions::Action action,
                    std::string description) {
    return BindingSpec{
        .scope = std::move(scope),
        .chord = std::move(chord),
        .action = std::move(action),
        .description = std::move(description),
    };
}

BindingSpec global(KeyChord chord, actions::Action action, std::string description) {
    return binding(KeyScope::global(), std::move(chord), std::move(action), std::move(description));
}

BindingSpec scoped(std::string scope,
                   KeyChord chord,
                   actions::Action action,
                   std::string description) {
    return binding(
        KeyScope{std::move(scope)}, std::move(chord), std::move(action), std::move(description));
}

KeyChord single(Key key) {
    return KeyChord::single(key);
}

std::string named_key_label(KeyCode code) {
    switch (code) {
        case KeyCode::kChar:
        case KeyCode::kText:
            return "";
        case KeyCode::kTab:
            return "Tab";
        case KeyCode::kEnter:
            return "Enter";
        case KeyCode::kEscape:
            return "Esc";
        case KeyCode::kBackspace:
            return "Backspace";
        case KeyCode::kDelete:
            return "Delete";
        case KeyCode::kPageUp:
            return "PageUp";
        case KeyCode::kPageDown:
            return "PageDown";
        case KeyCode::kHome:
            return "Home";
        case KeyCode::kEnd:
            return "End";
        case KeyCode::kArrowUp:
            return "Up";
        case KeyCode::kArrowDown:
            return "Down";
        case KeyCode::kArrowLeft:
            return "Left";
        case KeyCode::kArrowRight:
            return "Right";
    }
    return "";
}

}  // namespace

KeyMap::KeyMap(std::int64_t chord_timeout_ms) : chord_timeout_ms_(chord_timeout_ms) {}

bool KeyMap::awaiting_chord() const noexcept {
    return !pending_.empty();
}

bool KeyMap::bind(ui::KeyScope scope,
                  ui::KeyChord chord,
                  actions::Action action,
                  std::string description) {
    if (chord.empty() || description.empty() || has_duplicate(scope, chord)) {
        return false;
    }
    bindings_.push_back(Binding{
        .scope = std::move(scope),
        .chord = std::move(chord),
        .action = std::move(action),
        .description = std::move(description),
    });
    return true;
}

bool KeyMap::bind(BindingSpec spec) {
    return bind(std::move(spec.scope),
                std::move(spec.chord),
                std::move(spec.action),
                std::move(spec.description));
}

std::optional<actions::Action> KeyMap::handle_key(const ui::KeyScope& scope,
                                                  const ui::Key& key,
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

std::span<const Binding> KeyMap::bindings() const noexcept {
    return bindings_;
}

std::vector<ui::popups::HelpCommand> KeyMap::help_commands() const {
    std::vector<ui::popups::HelpCommand> commands;
    commands.reserve(bindings_.size());
    for (const auto& binding : bindings_) {
        commands.push_back(ui::popups::HelpCommand{
            .scope = std::string{binding.scope.as_str()},
            .key = chord_label(binding.chord),
            .description = binding.description,
        });
    }
    return commands;
}

bool KeyMap::has_duplicate(const ui::KeyScope& scope, const ui::KeyChord& chord) const {
    return std::ranges::any_of(bindings_, [&](const Binding& binding) {
        return binding.scope == scope && binding.chord == chord;
    });
}

std::optional<actions::Action> KeyMap::exact_match(const ui::KeyScope& scope) const {
    const auto it = std::ranges::find_if(bindings_, [&](const Binding& binding) {
        return binding.scope == scope && pending_matches(binding.chord.keys());
    });
    if (it == bindings_.end()) {
        return std::nullopt;
    }
    return it->action;
}

bool KeyMap::has_prefix(const ui::KeyScope& scope) const {
    return std::ranges::any_of(bindings_, [&](const Binding& binding) {
        return binding.scope == scope && pending_is_prefix_of(binding.chord.keys());
    });
}

bool KeyMap::pending_matches(std::span<const ui::Key> keys) const {
    return pending_.size() == keys.size() && std::ranges::equal(pending_, keys);
}

bool KeyMap::pending_is_prefix_of(std::span<const ui::Key> keys) const {
    return pending_.size() < keys.size() &&
           std::ranges::equal(pending_, keys.first(pending_.size()));
}

std::optional<actions::Action> KeyMap::resolve_pending(const ui::KeyScope& scope) const {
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

std::optional<actions::Action> KeyMap::restart_with(const ui::KeyScope& scope,
                                                    const ui::Key& key,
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

std::vector<BindingSpec> default_binding_specs() {
    return {
        global(single(Key::character('q')), Quit{}, "quit"),
        global(single(Key::named(KeyCode::kEscape)),
               actions::CancelOperation{},
               "cancel background operation"),
        scoped("snapshots", single(Key::character('s')), actions::SaveSnapshot{}, "save snapshot"),
        global(single(Key::character('?')), OpenHelp{}, "show help"),
        global(single(Key::character(':')), actions::OpenCommandPrompt{}, "command prompt"),
        global(single(Key::character('p')), actions::OpenProjectPicker{}, "project/session picker"),
        global(single(Key::character('g')),
               actions::OpenGlobalSearch{},
               "search all sessions, windows and panes"),
        scoped("windows",
               single(Key::character('m')),
               actions::OpenLayoutPicker{actions::LayoutOperation::kMoveWindow},
               "move window to session"),
        scoped("windows",
               single(Key::character('L')),
               actions::OpenLayoutPicker{actions::LayoutOperation::kSelectLayout},
               "choose layout"),
        scoped("panes",
               single(Key::character('J')),
               actions::OpenLayoutPicker{actions::LayoutOperation::kJoinPane},
               "join pane into window"),
        scoped("panes",
               single(Key::character('S')),
               actions::OpenLayoutPicker{actions::LayoutOperation::kSwapPane},
               "swap pane"),
        scoped("panes",
               single(Key::character('o')),
               actions::OpenLayoutPicker{actions::LayoutOperation::kRotate},
               "rotate panes"),
        scoped("panes",
               single(Key::character('L')),
               actions::OpenLayoutPicker{actions::LayoutOperation::kSelectLayout},
               "choose layout"),
        global(single(Key::named(KeyCode::kTab)), FocusNext{}, "focus next panel"),
        global(single(Key::named(KeyCode::kTab, true)), FocusPrevious{}, "focus previous panel"),
        global(single(Key::character('/')), FocusFilter{}, "focus filter"),
        global(single(Key::character('r')), Refresh{}, "refresh"),
        global(single(Key::character('T')), OpenTemplatePicker{}, "materialize template"),
        scoped("sessions",
               single(Key::character('n')),
               OpenManagementInput{InputOperation::kNewSession},
               "new session"),
        scoped("sessions",
               single(Key::character('R')),
               OpenManagementInput{InputOperation::kRenameSession},
               "rename selected session"),
        scoped("windows",
               single(Key::character('n')),
               OpenManagementInput{InputOperation::kNewWindow},
               "new window"),
        scoped("windows",
               single(Key::character('R')),
               OpenManagementInput{InputOperation::kRenameWindow},
               "rename selected window"),
        global(single(Key::character('0')), FocusPanel{.panel_id = "main"}, "focus main panel"),
        global(single(Key::character('1')), FocusPanel{.panel_id = "status"}, "focus status panel"),
        global(single(Key::character('2')),
               FocusPanel{.panel_id = "sessions"},
               "focus sessions panel"),
        global(
            single(Key::character('3')), FocusPanel{.panel_id = "windows"}, "focus windows panel"),
        global(single(Key::character('4')), FocusPanel{.panel_id = "panes"}, "focus panes panel"),
        global(single(Key::character('5')),
               FocusPanel{.panel_id = "snapshots"},
               "focus snapshots panel"),
        scoped("sessions",
               single(Key::named(KeyCode::kEnter)),
               AttachSelectedSession{},
               "open selected session"),
        scoped("sessions",
               single(Key::character('s')),
               SwitchSelectedSession{},
               "switch to selected session"),
        scoped("sessions",
               single(Key::character('x')),
               KillSelectedSession{},
               "kill selected session"),
        scoped("windows",
               single(Key::named(KeyCode::kEnter)),
               SwitchSelectedWindow{},
               "switch to selected window"),
        scoped(
            "windows", single(Key::character('x')), KillSelectedWindow{}, "kill selected window"),
        scoped("panes",
               single(Key::named(KeyCode::kEnter)),
               SwitchSelectedPane{},
               "switch to selected pane"),
        scoped("panes",
               single(Key::character('s')),
               SplitSelectedPane{.direction = tmux::SplitDirection::kHorizontal},
               "split selected pane"),
        scoped("panes",
               single(Key::character('v')),
               SplitSelectedPane{.direction = tmux::SplitDirection::kVertical},
               "split selected pane vertically"),
        scoped("panes", single(Key::character('x')), KillSelectedPane{}, "kill selected pane"),
        scoped("panes", single(Key::character('b')), BreakSelectedPane{}, "break selected pane"),
        scoped("panes",
               single(Key::character('z')),
               ToggleSelectedPaneZoom{},
               "toggle selected pane zoom"),
        scoped("snapshots",
               single(Key::named(KeyCode::kEnter)),
               RestoreSelectedSnapshot{},
               "restore selected snapshot"),
        scoped("snapshots",
               single(Key::character('x')),
               DeleteSelectedSnapshot{},
               "delete selected snapshot"),
    };
}

bool register_bindings(KeyMap& keymap, std::span<const BindingSpec> specs) {
    for (const auto& spec : specs) {
        if (!keymap.bind(spec.scope, spec.chord, spec.action, spec.description)) {
            return false;
        }
    }
    return true;
}

KeyMap default_keymap() {
    KeyMap keymap;
    (void)register_bindings(keymap, default_binding_specs());
    return keymap;
}

std::string key_label(const ui::Key& key) {
    std::string label;
    if (key.ctrl) {
        label += "Ctrl-";
    }
    if (key.alt) {
        label += "Alt-";
    }
    if (key.shift && key.code != KeyCode::kChar) {
        label += "Shift-";
    }

    if (key.code == KeyCode::kChar) {
        label += key.ch;
        return label;
    }
    label += named_key_label(key.code);
    return label;
}

std::string chord_label(const ui::KeyChord& chord) {
    std::string label;
    for (const auto& key : chord.keys()) {
        if (!label.empty()) {
            label += ' ';
        }
        label += key_label(key);
    }
    return label;
}

}  // namespace lazytmux::keybinds
