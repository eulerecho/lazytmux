#pragma once

#include <lazytmux/tmux/commands.hpp>
#include <lazytmux/tmux/ids.hpp>

#include <array>
#include <cstddef>
#include <deque>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

/// @file
/// @brief Typed application actions for TUI keybindings and handlers.

namespace lazytmux::actions {

enum class ActionGroup {
    kApp,
    kSessions,
    kWindows,
    kPanes,
    kTemplates,
    kSnapshots,
    kPopups,
};

struct ActionMetadata {
    std::string_view name;
    ActionGroup group;
};

struct Quit {
    bool operator==(const Quit&) const = default;
};

/// @brief Save the selected server's snapshot in the background.
struct SaveSnapshot {
    bool operator==(const SaveSnapshot&) const = default;
};

/// @brief Cancel the current background operation and wait for cleanup asynchronously.
struct CancelOperation {
    bool operator==(const CancelOperation&) const = default;
};

struct Refresh {
    bool operator==(const Refresh&) const = default;
};

struct FocusNext {
    bool operator==(const FocusNext&) const = default;
};

struct FocusPrevious {
    bool operator==(const FocusPrevious&) const = default;
};

struct FocusPanel {
    std::string panel_id;

    bool operator==(const FocusPanel&) const = default;
};

struct FocusFilter {
    bool operator==(const FocusFilter&) const = default;
};

struct OpenHelp {
    bool operator==(const OpenHelp&) const = default;
};

/// @brief Open a guarded command prompt with completion and session history.
struct OpenCommandPrompt {
    bool operator==(const OpenCommandPrompt&) const = default;
};

/// @brief Pick an existing session or a directory for a new project session.
struct OpenProjectPicker {
    bool operator==(const OpenProjectPicker&) const = default;
};

/// @brief Search every session, window, and pane on the selected server.
struct OpenGlobalSearch {
    bool operator==(const OpenGlobalSearch&) const = default;
};

/// @brief Layout workflow to collect destinations or layout options for.
enum class LayoutOperation { kMoveWindow, kJoinPane, kSwapPane, kRotate, kSelectLayout };

/// @brief Open a destination or layout picker using the current selection.
struct OpenLayoutPicker {
    LayoutOperation operation;
    bool operator==(const OpenLayoutPicker&) const = default;
};

/// @brief Swap two panes by stable id.
struct SwapPanes {
    tmux::PaneId lhs;
    tmux::PaneId rhs;
    bool operator==(const SwapPanes&) const = default;
};

/// @brief Apply a built-in tmux layout to one window.
struct SelectLayout {
    tmux::WindowId window;
    tmux::Layout layout;
    bool operator==(const SelectLayout&) const = default;
};

/// @brief Management operation whose arguments are collected interactively.
enum class InputOperation { kNewSession, kRenameSession, kNewWindow, kRenameWindow };

/// @brief Open a name prompt for the selected management operation.
struct OpenManagementInput {
    /// @brief Operation to perform after the prompts are submitted.
    InputOperation operation;
    bool operator==(const OpenManagementInput&) const = default;
};

struct AttachSelectedSession {
    bool operator==(const AttachSelectedSession&) const = default;
};

struct SwitchSelectedSession {
    bool operator==(const SwitchSelectedSession&) const = default;
};

struct KillSelectedSession {
    bool operator==(const KillSelectedSession&) const = default;
};

struct AttachSession {
    tmux::SessionName session;
    /// @brief Optional stable window or pane target inside the session.
    std::optional<tmux::SwitchTarget> target{};

    bool operator==(const AttachSession&) const = default;
};

struct SwitchSession {
    tmux::SwitchTarget target;

    bool operator==(const SwitchSession&) const = default;
};

struct NewSession {
    tmux::SessionName session;
    std::filesystem::path path;
    bool detached{};

    bool operator==(const NewSession&) const = default;
};

struct RenameSession {
    tmux::SessionName session;
    tmux::SessionName new_name;

    bool operator==(const RenameSession&) const = default;
};

struct KillSession {
    tmux::SessionName session;

    bool operator==(const KillSession&) const = default;
};

struct SwitchSelectedWindow {
    bool operator==(const SwitchSelectedWindow&) const = default;
};

struct KillSelectedWindow {
    bool operator==(const KillSelectedWindow&) const = default;
};

struct NewWindow {
    tmux::SessionName session;
    std::string name;
    std::filesystem::path path;

    bool operator==(const NewWindow&) const = default;
};

struct RenameWindow {
    tmux::WindowId window;
    std::string name;

    bool operator==(const RenameWindow&) const = default;
};

struct KillWindow {
    tmux::WindowId window;

    bool operator==(const KillWindow&) const = default;
};

struct SwapWindows {
    tmux::WindowId lhs;
    tmux::WindowId rhs;

    bool operator==(const SwapWindows&) const = default;
};

struct MoveWindow {
    tmux::WindowId window;
    tmux::SessionName destination_session;

    bool operator==(const MoveWindow&) const = default;
};

struct SplitPane {
    tmux::PaneId pane;
    std::filesystem::path path;
    tmux::SplitDirection direction{tmux::SplitDirection::kHorizontal};

    bool operator==(const SplitPane&) const = default;
};

struct KillPane {
    tmux::PaneId pane;

    bool operator==(const KillPane&) const = default;
};

struct RotatePanes {
    tmux::WindowId window;
    tmux::RotateDirection direction{tmux::RotateDirection::kDown};

    bool operator==(const RotatePanes&) const = default;
};

struct BreakPane {
    tmux::PaneId pane;

    bool operator==(const BreakPane&) const = default;
};

struct JoinPane {
    tmux::PaneId pane;
    tmux::WindowId destination;

    bool operator==(const JoinPane&) const = default;
};

struct TogglePaneZoom {
    tmux::PaneId pane;

    bool operator==(const TogglePaneZoom&) const = default;
};

struct SendKeys {
    tmux::PaneId pane;
    std::string keys;
    tmux::SendEnter enter{tmux::SendEnter::kNo};

    bool operator==(const SendKeys&) const = default;
};

struct SwitchSelectedPane {
    bool operator==(const SwitchSelectedPane&) const = default;
};

struct SplitSelectedPane {
    tmux::SplitDirection direction{tmux::SplitDirection::kHorizontal};

    bool operator==(const SplitSelectedPane&) const = default;
};

struct KillSelectedPane {
    bool operator==(const KillSelectedPane&) const = default;
};

struct BreakSelectedPane {
    bool operator==(const BreakSelectedPane&) const = default;
};

struct ToggleSelectedPaneZoom {
    bool operator==(const ToggleSelectedPaneZoom&) const = default;
};

struct OpenTemplatePicker {
    bool operator==(const OpenTemplatePicker&) const = default;
};

struct MaterializeTemplate {
    tmux::SessionName session;
    tmux::TemplateName template_name;
    std::filesystem::path path;

    bool operator==(const MaterializeTemplate&) const = default;
};

struct RefreshSnapshots {
    bool operator==(const RefreshSnapshots&) const = default;
};

struct RestoreSnapshot {
    std::filesystem::path path;

    bool operator==(const RestoreSnapshot&) const = default;
};

struct DeleteSnapshot {
    std::filesystem::path path;

    bool operator==(const DeleteSnapshot&) const = default;
};

struct RestoreSelectedSnapshot {
    bool operator==(const RestoreSelectedSnapshot&) const = default;
};

struct DeleteSelectedSnapshot {
    bool operator==(const DeleteSelectedSnapshot&) const = default;
};

struct ConfirmAccepted {
    std::string popup_id;

    bool operator==(const ConfirmAccepted&) const = default;
};

struct ConfirmRejected {
    std::string popup_id;

    bool operator==(const ConfirmRejected&) const = default;
};

struct InputSubmitted {
    std::string popup_id;
    std::string value;

    bool operator==(const InputSubmitted&) const = default;
};

struct PickerSubmitted {
    std::string popup_id;
    std::string choice_id;

    bool operator==(const PickerSubmitted&) const = default;
};

using Action = std::variant<Quit,
                            SaveSnapshot,
                            CancelOperation,
                            Refresh,
                            FocusNext,
                            FocusPrevious,
                            FocusPanel,
                            FocusFilter,
                            OpenHelp,
                            OpenCommandPrompt,
                            OpenProjectPicker,
                            OpenGlobalSearch,
                            OpenLayoutPicker,
                            SwapPanes,
                            SelectLayout,
                            OpenManagementInput,
                            AttachSelectedSession,
                            SwitchSelectedSession,
                            KillSelectedSession,
                            AttachSession,
                            SwitchSession,
                            NewSession,
                            RenameSession,
                            KillSession,
                            SwitchSelectedWindow,
                            KillSelectedWindow,
                            NewWindow,
                            RenameWindow,
                            KillWindow,
                            SwapWindows,
                            MoveWindow,
                            SplitPane,
                            KillPane,
                            RotatePanes,
                            BreakPane,
                            JoinPane,
                            TogglePaneZoom,
                            SendKeys,
                            SwitchSelectedPane,
                            SplitSelectedPane,
                            KillSelectedPane,
                            BreakSelectedPane,
                            ToggleSelectedPaneZoom,
                            OpenTemplatePicker,
                            MaterializeTemplate,
                            RefreshSnapshots,
                            RestoreSnapshot,
                            DeleteSnapshot,
                            RestoreSelectedSnapshot,
                            DeleteSelectedSnapshot,
                            ConfirmAccepted,
                            ConfirmRejected,
                            InputSubmitted,
                            PickerSubmitted>;

[[nodiscard]] ActionMetadata action_metadata(const Action& action);
[[nodiscard]] std::string_view action_name(const Action& action);
[[nodiscard]] ActionGroup action_group(const Action& action);
[[nodiscard]] std::string_view action_group_name(ActionGroup group);

namespace detail {

template <typename T, typename Variant>
struct VariantIndex;

template <typename T, typename... Rest>
struct VariantIndex<T, std::variant<T, Rest...>> : std::integral_constant<std::size_t, 0> {};

template <typename T, typename First, typename... Rest>
struct VariantIndex<T, std::variant<First, Rest...>>
    : std::integral_constant<std::size_t, 1 + VariantIndex<T, std::variant<Rest...>>::value> {};

template <typename T>
inline constexpr std::size_t kActionIndex = VariantIndex<T, Action>::value;

}  // namespace detail

/// @brief Dispatch table for typed application actions.
class Dispatcher {
public:
    template <typename T>
    using HandlerFor = std::function<void(const T&)>;

    template <typename T>
    void on(HandlerFor<T> handler) {
        handlers_[detail::kActionIndex<T>] = [handler = std::move(handler)](const Action& action) {
            handler(std::get<T>(action));
        };
    }

    void dispatch(Action action);
    void enqueue(Action action);

private:
    using Handler = std::function<void(const Action&)>;

    void drain();

    std::array<std::optional<Handler>, std::variant_size_v<Action>> handlers_;
    std::deque<Action> pending_;
    bool dispatching_{};
};

}  // namespace lazytmux::actions
