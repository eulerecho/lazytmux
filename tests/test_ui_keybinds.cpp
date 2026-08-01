#include <lazytmux/ui/ftxui_key.hpp>
#include <lazytmux/ui/keybinds.hpp>

#include <ftxui/component/event.hpp>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <utility>

namespace lazytmux::ui {
namespace {

TEST(InputDecoderTest, UnicodeAndMultiCharacterEventsAreLiteral) {
    EXPECT_EQ(key_from_ftxui(ftxui::Event::Character("界")), Key::literal("界"));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::Character("quit")), Key::literal("quit"));
}

TEST(InputDecoderTest, ConfigurableControlAndAltShortcutsDecodeFromTerminalBytes) {
    EXPECT_EQ(key_from_ftxui(ftxui::Event::Special("\x10")), Key::character('p', true));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::Special("\x0f")), Key::character('o', true));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::Special("\x1bp")), Key::character('p', false, true));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::Special("\x1b\x10")), Key::character('p', true, true));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::Special("\n")), Key::named(KeyCode::kEnter));
}

TEST(InputDecoderTest, BracketedPasteIsAtomicAndNeverAShortcut) {
    InputDecoder decoder;
    EXPECT_FALSE(decoder.decode(ftxui::Event::Special("\x1b[200~")));
    EXPECT_FALSE(decoder.decode(ftxui::Event::Character("q")));
    EXPECT_FALSE(decoder.decode(ftxui::Event::Return));
    EXPECT_FALSE(decoder.decode(ftxui::Event::CtrlC));
    EXPECT_FALSE(decoder.decode(ftxui::Event::Custom));
    const auto paste = decoder.decode(ftxui::Event::Special("\x1b[201~"));
    ASSERT_TRUE(paste);
    EXPECT_EQ(paste->code, KeyCode::kText);
    EXPECT_EQ(paste->text, "q\n\x03");
    EXPECT_EQ(decoder.decode(ftxui::Event::Character("q")), Key::character('q'));
}

TEST(InputDecoderTest, OversizedPasteIsDiscardedUntilEndMarker) {
    InputDecoder decoder;
    (void)decoder.decode(ftxui::Event::Special("\x1b[200~"));
    (void)decoder.decode(ftxui::Event::Character(std::string(65537, 'x')));
    (void)decoder.decode(ftxui::Event::Character("q"));
    EXPECT_EQ(decoder.decode(ftxui::Event::Special("\x1b[201~")), Key::literal(""));
}

KeyScope scope(std::string name) {
    return KeyScope{std::move(name)};
}

template <typename T>
const T* action_as(const std::optional<Action>& action) {
    if (!action.has_value()) {
        return nullptr;
    }
    return std::get_if<T>(&*action);
}

TEST(KeyMapTest, GlobalBindingWorksInAnyScope) {
    KeyMap keys;
    ASSERT_TRUE(keys.bind(KeyScope::global(), KeyChord::single(Key::character('q')), Quit{}));

    const auto action = keys.handle_key(scope("details"), Key::character('q'), 100);

    EXPECT_NE(action_as<Quit>(action), nullptr);
}

TEST(KeyMapTest, ScopedBindingOverridesGlobalBinding) {
    KeyMap keys;
    ASSERT_TRUE(
        keys.bind(KeyScope::global(), KeyChord::single(Key::named(KeyCode::kTab)), FocusNext{}));
    ASSERT_TRUE(keys.bind(scope("details"),
                          KeyChord::single(Key::named(KeyCode::kTab)),
                          OpenPopup{.id = "details-help"}));

    const auto action = keys.handle_key(scope("details"), Key::named(KeyCode::kTab), 100);

    const auto* popup = action_as<OpenPopup>(action);
    ASSERT_NE(popup, nullptr);
    EXPECT_EQ(popup->id, "details-help");
}

TEST(KeyMapTest, UnknownKeyReturnsNoAction) {
    KeyMap keys;
    ASSERT_TRUE(keys.bind(KeyScope::global(), KeyChord::single(Key::character('q')), Quit{}));

    EXPECT_FALSE(keys.handle_key(scope("sessions"), Key::character('x'), 100).has_value());
}

TEST(KeyMapTest, DuplicateBindingIsRejected) {
    KeyMap keys;
    ASSERT_TRUE(keys.bind(scope("sessions"), KeyChord::single(Key::character('j')), FocusNext{}));

    EXPECT_FALSE(keys.bind(scope("sessions"), KeyChord::single(Key::character('j')), Refresh{}));
}

TEST(KeyMapTest, MultiKeyChordCompletesAndResetsOnTimeout) {
    KeyMap keys{1000};
    ASSERT_TRUE(keys.bind(KeyScope::global(),
                          KeyChord::sequence({Key::character('g'), Key::character('g')}),
                          Refresh{}));

    EXPECT_FALSE(keys.handle_key(scope("sessions"), Key::character('g'), 100).has_value());
    EXPECT_NE(action_as<Refresh>(keys.handle_key(scope("sessions"), Key::character('g'), 200)),
              nullptr);

    EXPECT_FALSE(keys.handle_key(scope("sessions"), Key::character('g'), 1000).has_value());
    EXPECT_FALSE(keys.handle_key(scope("sessions"), Key::character('g'), 2101).has_value());
    EXPECT_NE(action_as<Refresh>(keys.handle_key(scope("sessions"), Key::character('g'), 2200)),
              nullptr);
}

TEST(KeyMapTest, MultiKeyChordResetsOnMismatch) {
    KeyMap keys;
    ASSERT_TRUE(keys.bind(KeyScope::global(),
                          KeyChord::sequence({Key::character('g'), Key::character('g')}),
                          Refresh{}));

    EXPECT_FALSE(keys.handle_key(scope("sessions"), Key::character('g'), 100).has_value());
    EXPECT_FALSE(keys.handle_key(scope("sessions"), Key::character('x'), 200).has_value());
    EXPECT_FALSE(keys.handle_key(scope("sessions"), Key::character('g'), 300).has_value());
    EXPECT_NE(action_as<Refresh>(keys.handle_key(scope("sessions"), Key::character('g'), 400)),
              nullptr);
}

TEST(FtxuiKeyTest, TranslatesSupportedFtxuiEvents) {
    EXPECT_EQ(key_from_ftxui(ftxui::Event::Character("q")), Key::character('q'));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::Tab), Key::named(KeyCode::kTab));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::TabReverse), Key::named(KeyCode::kTab, true));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::Escape), Key::named(KeyCode::kEscape));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::Backspace), Key::named(KeyCode::kBackspace));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::Delete), Key::named(KeyCode::kDelete));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::PageUp), Key::named(KeyCode::kPageUp));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::PageDown), Key::named(KeyCode::kPageDown));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::Home), Key::named(KeyCode::kHome));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::End), Key::named(KeyCode::kEnd));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::ArrowDown), Key::named(KeyCode::kArrowDown));
}

TEST(KeyMapTest, ConvertsEditingControlKeysFromTerminalEvents) {
    EXPECT_EQ(key_from_ftxui(ftxui::Event::CtrlU), Key::character('u', true));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::CtrlW), Key::character('w', true));
    EXPECT_EQ(key_from_ftxui(ftxui::Event::CtrlC), Key::character('c', true));
}

}  // namespace
}  // namespace lazytmux::ui
