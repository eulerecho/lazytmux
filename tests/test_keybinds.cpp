#include <lazytmux/keybinds.hpp>

#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <utility>

namespace lazytmux::keybinds {

TEST(ConfiguredKeymapTest, RejectsConflictsPrefixesAndUnknownActions) {
    EXPECT_FALSE(configured_keymap({{"app.global_search", "q"}}));
    EXPECT_FALSE(configured_keymap({{"app.global_search", "q g"}}));
    EXPECT_FALSE(configured_keymap({{"app.global_search", "x"}}));
    EXPECT_FALSE(configured_keymap({{"no.such.action", "Ctrl-p"}}));
    EXPECT_FALSE(configured_keymap({{"app.global_search", "F99"}}));
    EXPECT_FALSE(configured_keymap({{"app.global_search", "Ctrl-i"}}));
    EXPECT_FALSE(configured_keymap({{"app.global_search", "Ctrl-$"}}));
}

TEST(ConfiguredKeymapTest, RemappingUpdatesDispatchAndHelpTogether) {
    auto configured = configured_keymap({{"app.global_search", "Ctrl-p"}});
    ASSERT_TRUE(configured);
    auto action =
        configured->handle_key(ui::KeyScope::global(), ui::Key::character('p', true), 100);
    ASSERT_TRUE(action);
    EXPECT_TRUE(std::holds_alternative<actions::OpenGlobalSearch>(*action));
    EXPECT_FALSE(configured->handle_key(ui::KeyScope::global(), ui::Key::character('g'), 110));
    bool found = false;
    for (const auto& binding : configured->bindings()) {
        if (std::holds_alternative<actions::OpenGlobalSearch>(binding.action)) {
            EXPECT_EQ(chord_label(binding.chord), "Ctrl-p");
            found = true;
        }
    }
    EXPECT_TRUE(found);
}
namespace {

ui::KeyScope scope(std::string name) {
    return ui::KeyScope{std::move(name)};
}

template <typename T>
const T* action_as(const std::optional<actions::Action>& action) {
    if (!action.has_value()) {
        return nullptr;
    }
    return std::get_if<T>(&*action);
}

TEST(KeybindTest, DefaultBindingsHaveMatchingHelpMetadata) {
    const auto keymap = default_keymap();
    const auto help = keymap.help_commands();

    ASSERT_EQ(keymap.bindings().size(), help.size());
    for (std::size_t index = 0; index < keymap.bindings().size(); ++index) {
        const auto& binding = keymap.bindings()[index];
        EXPECT_EQ(help[index].scope, binding.scope.as_str());
        EXPECT_EQ(help[index].key, chord_label(binding.chord));
        EXPECT_EQ(help[index].description, binding.description);
        EXPECT_FALSE(help[index].key.empty());
        EXPECT_FALSE(help[index].description.empty());
    }
}

TEST(KeybindTest, DefaultKeymapRoutesGlobalActions) {
    auto keymap = default_keymap();

    EXPECT_NE(action_as<actions::Quit>(
                  keymap.handle_key(scope("sessions"), ui::Key::character('q'), 100)),
              nullptr);
    EXPECT_NE(action_as<actions::OpenHelp>(
                  keymap.handle_key(scope("sessions"), ui::Key::character('?'), 200)),
              nullptr);
    EXPECT_NE(action_as<actions::FocusPrevious>(keymap.handle_key(
                  scope("sessions"), ui::Key::named(ui::KeyCode::kTab, true), 300)),
              nullptr);
    EXPECT_NE(action_as<actions::FocusFilter>(
                  keymap.handle_key(scope("sessions"), ui::Key::character('/'), 400)),
              nullptr);

    const auto focus = keymap.handle_key(scope("sessions"), ui::Key::character('2'), 500);
    const auto* panel = action_as<actions::FocusPanel>(focus);
    ASSERT_NE(panel, nullptr);
    EXPECT_EQ(panel->panel_id, "sessions");
}

TEST(KeybindTest, DefaultKeymapRoutesPanelActions) {
    auto keymap = default_keymap();

    EXPECT_NE(action_as<actions::AttachSelectedSession>(
                  keymap.handle_key(scope("sessions"), ui::Key::named(ui::KeyCode::kEnter), 100)),
              nullptr);
    EXPECT_NE(action_as<actions::SwitchSelectedSession>(
                  keymap.handle_key(scope("sessions"), ui::Key::character('s'), 110)),
              nullptr);
    EXPECT_NE(action_as<actions::KillSelectedSession>(
                  keymap.handle_key(scope("sessions"), ui::Key::character('x'), 120)),
              nullptr);
    EXPECT_NE(action_as<actions::SwitchSelectedWindow>(
                  keymap.handle_key(scope("windows"), ui::Key::named(ui::KeyCode::kEnter), 130)),
              nullptr);
    EXPECT_NE(action_as<actions::KillSelectedWindow>(
                  keymap.handle_key(scope("windows"), ui::Key::character('x'), 140)),
              nullptr);
    EXPECT_NE(action_as<actions::SwitchSelectedPane>(
                  keymap.handle_key(scope("panes"), ui::Key::named(ui::KeyCode::kEnter), 150)),
              nullptr);
    EXPECT_NE(action_as<actions::SplitSelectedPane>(
                  keymap.handle_key(scope("panes"), ui::Key::character('s'), 160)),
              nullptr);
    EXPECT_NE(action_as<actions::ToggleSelectedPaneZoom>(
                  keymap.handle_key(scope("panes"), ui::Key::character('z'), 170)),
              nullptr);
    EXPECT_NE(action_as<actions::RestoreSelectedSnapshot>(
                  keymap.handle_key(scope("snapshots"), ui::Key::named(ui::KeyCode::kEnter), 180)),
              nullptr);
    EXPECT_NE(action_as<actions::DeleteSelectedSnapshot>(
                  keymap.handle_key(scope("snapshots"), ui::Key::character('x'), 190)),
              nullptr);
}

TEST(KeybindTest, DuplicateKeyInSameScopeFailsRegistration) {
    KeyMap keymap;

    ASSERT_TRUE(keymap.bind(ui::KeyScope::global(),
                            ui::KeyChord::single(ui::Key::character('q')),
                            actions::Quit{},
                            "quit"));
    EXPECT_FALSE(keymap.bind(ui::KeyScope::global(),
                             ui::KeyChord::single(ui::Key::character('q')),
                             actions::OpenHelp{},
                             "show help"));
    EXPECT_TRUE(keymap.bind(scope("sessions"),
                            ui::KeyChord::single(ui::Key::character('q')),
                            actions::OpenHelp{},
                            "show help"));
}

TEST(KeybindTest, ScopedBindingOverridesGlobalBinding) {
    KeyMap keymap;
    ASSERT_TRUE(keymap.bind(ui::KeyScope::global(),
                            ui::KeyChord::single(ui::Key::character('r')),
                            actions::Refresh{},
                            "refresh"));
    ASSERT_TRUE(keymap.bind(scope("sessions"),
                            ui::KeyChord::single(ui::Key::character('r')),
                            actions::OpenHelp{},
                            "show help"));

    EXPECT_NE(action_as<actions::OpenHelp>(
                  keymap.handle_key(scope("sessions"), ui::Key::character('r'), 100)),
              nullptr);
    EXPECT_NE(action_as<actions::Refresh>(
                  keymap.handle_key(scope("windows"), ui::Key::character('r'), 200)),
              nullptr);
}

TEST(KeybindTest, MultiKeyChordCompletesAndResetsOnTimeout) {
    KeyMap keymap{1000};
    ASSERT_TRUE(
        keymap.bind(ui::KeyScope::global(),
                    ui::KeyChord::sequence({ui::Key::character('g'), ui::Key::character('g')}),
                    actions::Refresh{},
                    "refresh"));

    EXPECT_FALSE(keymap.handle_key(scope("sessions"), ui::Key::character('g'), 100).has_value());
    EXPECT_NE(action_as<actions::Refresh>(
                  keymap.handle_key(scope("sessions"), ui::Key::character('g'), 200)),
              nullptr);

    EXPECT_FALSE(keymap.handle_key(scope("sessions"), ui::Key::character('g'), 1000).has_value());
    EXPECT_FALSE(keymap.handle_key(scope("sessions"), ui::Key::character('g'), 2101).has_value());
    EXPECT_NE(action_as<actions::Refresh>(
                  keymap.handle_key(scope("sessions"), ui::Key::character('g'), 2200)),
              nullptr);
}

TEST(KeybindTest, KeyLabelsAreReadable) {
    EXPECT_EQ(key_label(ui::Key::character('q')), "q");
    EXPECT_EQ(key_label(ui::Key::character('c', true)), "Ctrl-c");
    EXPECT_EQ(key_label(ui::Key::character('x', false, true)), "Alt-x");
    EXPECT_EQ(key_label(ui::Key::named(ui::KeyCode::kTab, true)), "Shift-Tab");
    EXPECT_EQ(
        chord_label(ui::KeyChord::sequence({ui::Key::character('g'), ui::Key::character('g')})),
        "g g");
}

}  // namespace
}  // namespace lazytmux::keybinds
