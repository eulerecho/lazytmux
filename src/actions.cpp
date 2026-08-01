#include <lazytmux/actions.hpp>

#include <utility>

namespace lazytmux::actions {
namespace {

ActionMetadata metadata_for(const Quit&) {
    return {.name = "app.quit", .group = ActionGroup::kApp};
}

ActionMetadata metadata_for(const SaveSnapshot&) {
    return {.name = "snapshots.save", .group = ActionGroup::kSnapshots};
}

ActionMetadata metadata_for(const CancelOperation&) {
    return {.name = "app.cancel_operation", .group = ActionGroup::kApp};
}

ActionMetadata metadata_for(const Refresh&) {
    return {.name = "app.refresh", .group = ActionGroup::kApp};
}

ActionMetadata metadata_for(const FocusNext&) {
    return {.name = "app.focus_next", .group = ActionGroup::kApp};
}

ActionMetadata metadata_for(const FocusPrevious&) {
    return {.name = "app.focus_previous", .group = ActionGroup::kApp};
}

ActionMetadata metadata_for(const FocusPanel&) {
    return {.name = "app.focus_panel", .group = ActionGroup::kApp};
}

ActionMetadata metadata_for(const FocusFilter&) {
    return {.name = "app.focus_filter", .group = ActionGroup::kApp};
}

ActionMetadata metadata_for(const OpenHelp&) {
    return {.name = "app.open_help", .group = ActionGroup::kApp};
}

ActionMetadata metadata_for(const OpenCommandPrompt&) {
    return {.name = "app.command_prompt", .group = ActionGroup::kApp};
}

ActionMetadata metadata_for(const OpenProjectPicker&) {
    return {.name = "app.project_picker", .group = ActionGroup::kApp};
}

ActionMetadata metadata_for(const OpenGlobalSearch&) {
    return {.name = "app.global_search", .group = ActionGroup::kApp};
}
ActionMetadata metadata_for(const OpenLayoutPicker&) {
    return {.name = "app.layout_picker", .group = ActionGroup::kApp};
}
ActionMetadata metadata_for(const SwapPanes&) {
    return {.name = "panes.swap", .group = ActionGroup::kPanes};
}
ActionMetadata metadata_for(const SelectLayout&) {
    return {.name = "windows.layout", .group = ActionGroup::kWindows};
}

ActionMetadata metadata_for(const OpenManagementInput&) {
    return {.name = "app.open_management_input", .group = ActionGroup::kApp};
}

ActionMetadata metadata_for(const AttachSelectedSession&) {
    return {.name = "sessions.attach_selected", .group = ActionGroup::kSessions};
}

ActionMetadata metadata_for(const SwitchSelectedSession&) {
    return {.name = "sessions.switch_selected", .group = ActionGroup::kSessions};
}

ActionMetadata metadata_for(const KillSelectedSession&) {
    return {.name = "sessions.kill_selected", .group = ActionGroup::kSessions};
}

ActionMetadata metadata_for(const AttachSession&) {
    return {.name = "sessions.attach", .group = ActionGroup::kSessions};
}

ActionMetadata metadata_for(const SwitchSession&) {
    return {.name = "sessions.switch", .group = ActionGroup::kSessions};
}

ActionMetadata metadata_for(const NewSession&) {
    return {.name = "sessions.new", .group = ActionGroup::kSessions};
}

ActionMetadata metadata_for(const RenameSession&) {
    return {.name = "sessions.rename", .group = ActionGroup::kSessions};
}

ActionMetadata metadata_for(const KillSession&) {
    return {.name = "sessions.kill", .group = ActionGroup::kSessions};
}

ActionMetadata metadata_for(const SwitchSelectedWindow&) {
    return {.name = "windows.switch_selected", .group = ActionGroup::kWindows};
}

ActionMetadata metadata_for(const KillSelectedWindow&) {
    return {.name = "windows.kill_selected", .group = ActionGroup::kWindows};
}

ActionMetadata metadata_for(const NewWindow&) {
    return {.name = "windows.new", .group = ActionGroup::kWindows};
}

ActionMetadata metadata_for(const RenameWindow&) {
    return {.name = "windows.rename", .group = ActionGroup::kWindows};
}

ActionMetadata metadata_for(const KillWindow&) {
    return {.name = "windows.kill", .group = ActionGroup::kWindows};
}

ActionMetadata metadata_for(const SwapWindows&) {
    return {.name = "windows.swap", .group = ActionGroup::kWindows};
}

ActionMetadata metadata_for(const MoveWindow&) {
    return {.name = "windows.move", .group = ActionGroup::kWindows};
}

ActionMetadata metadata_for(const SplitPane&) {
    return {.name = "panes.split", .group = ActionGroup::kPanes};
}

ActionMetadata metadata_for(const KillPane&) {
    return {.name = "panes.kill", .group = ActionGroup::kPanes};
}

ActionMetadata metadata_for(const RotatePanes&) {
    return {.name = "panes.rotate", .group = ActionGroup::kPanes};
}

ActionMetadata metadata_for(const BreakPane&) {
    return {.name = "panes.break", .group = ActionGroup::kPanes};
}

ActionMetadata metadata_for(const JoinPane&) {
    return {.name = "panes.join", .group = ActionGroup::kPanes};
}

ActionMetadata metadata_for(const TogglePaneZoom&) {
    return {.name = "panes.toggle_zoom", .group = ActionGroup::kPanes};
}

ActionMetadata metadata_for(const SendKeys&) {
    return {.name = "panes.send_keys", .group = ActionGroup::kPanes};
}

ActionMetadata metadata_for(const SwitchSelectedPane&) {
    return {.name = "panes.switch_selected", .group = ActionGroup::kPanes};
}

ActionMetadata metadata_for(const SplitSelectedPane&) {
    return {.name = "panes.split_selected", .group = ActionGroup::kPanes};
}

ActionMetadata metadata_for(const KillSelectedPane&) {
    return {.name = "panes.kill_selected", .group = ActionGroup::kPanes};
}

ActionMetadata metadata_for(const BreakSelectedPane&) {
    return {.name = "panes.break_selected", .group = ActionGroup::kPanes};
}

ActionMetadata metadata_for(const ToggleSelectedPaneZoom&) {
    return {.name = "panes.toggle_selected_zoom", .group = ActionGroup::kPanes};
}

ActionMetadata metadata_for(const OpenTemplatePicker&) {
    return {.name = "templates.open_picker", .group = ActionGroup::kTemplates};
}

ActionMetadata metadata_for(const MaterializeTemplate&) {
    return {.name = "templates.materialize", .group = ActionGroup::kTemplates};
}

ActionMetadata metadata_for(const RefreshSnapshots&) {
    return {.name = "snapshots.refresh", .group = ActionGroup::kSnapshots};
}

ActionMetadata metadata_for(const RestoreSnapshot&) {
    return {.name = "snapshots.restore", .group = ActionGroup::kSnapshots};
}

ActionMetadata metadata_for(const DeleteSnapshot&) {
    return {.name = "snapshots.delete", .group = ActionGroup::kSnapshots};
}

ActionMetadata metadata_for(const RestoreSelectedSnapshot&) {
    return {.name = "snapshots.restore_selected", .group = ActionGroup::kSnapshots};
}

ActionMetadata metadata_for(const DeleteSelectedSnapshot&) {
    return {.name = "snapshots.delete_selected", .group = ActionGroup::kSnapshots};
}

ActionMetadata metadata_for(const ConfirmAccepted&) {
    return {.name = "popups.confirm_accepted", .group = ActionGroup::kPopups};
}

ActionMetadata metadata_for(const ConfirmRejected&) {
    return {.name = "popups.confirm_rejected", .group = ActionGroup::kPopups};
}

ActionMetadata metadata_for(const InputSubmitted&) {
    return {.name = "popups.input_submitted", .group = ActionGroup::kPopups};
}

ActionMetadata metadata_for(const PickerSubmitted&) {
    return {.name = "popups.picker_submitted", .group = ActionGroup::kPopups};
}

}  // namespace

ActionMetadata action_metadata(const Action& action) {
    return std::visit([](const auto& concrete) { return metadata_for(concrete); }, action);
}

std::string_view action_name(const Action& action) {
    return action_metadata(action).name;
}

ActionGroup action_group(const Action& action) {
    return action_metadata(action).group;
}

std::string_view action_group_name(ActionGroup group) {
    switch (group) {
        case ActionGroup::kApp:
            return "app";
        case ActionGroup::kSessions:
            return "sessions";
        case ActionGroup::kWindows:
            return "windows";
        case ActionGroup::kPanes:
            return "panes";
        case ActionGroup::kTemplates:
            return "templates";
        case ActionGroup::kSnapshots:
            return "snapshots";
        case ActionGroup::kPopups:
            return "popups";
    }
    return "unknown";
}

void Dispatcher::dispatch(Action action) {
    enqueue(std::move(action));
    if (!dispatching_) {
        drain();
    }
}

void Dispatcher::enqueue(Action action) {
    pending_.push_back(std::move(action));
}

void Dispatcher::drain() {
    dispatching_ = true;
    while (!pending_.empty()) {
        auto action = std::move(pending_.front());
        pending_.pop_front();

        const auto& handler = handlers_[action.index()];
        if (handler.has_value()) {
            (*handler)(action);
        }
    }
    dispatching_ = false;
}

}  // namespace lazytmux::actions
