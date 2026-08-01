#include <lazytmux/actions.hpp>

#include <filesystem>
#include <gtest/gtest.h>
#include <set>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace lazytmux::actions {
namespace {

using tmux::PaneId;
using tmux::SessionName;
using tmux::TemplateName;
using tmux::WindowId;

SessionName session(std::string name = "dev") {
    return SessionName::from_validated(std::move(name));
}

WindowId window(std::string id = "@7") {
    return WindowId::from_validated(std::move(id));
}

PaneId pane(std::string id = "%3") {
    return PaneId::from_validated(std::move(id));
}

TemplateName template_name(std::string name = "rails") {
    return TemplateName::from_validated(std::move(name));
}

std::vector<Action> sample_actions() {
    return {
        Quit{},
        SaveSnapshot{},
        CancelOperation{},
        Refresh{},
        FocusNext{},
        FocusPrevious{},
        FocusPanel{.panel_id = "sessions"},
        FocusFilter{},
        OpenHelp{},
        OpenCommandPrompt{},
        OpenProjectPicker{},
        OpenGlobalSearch{},
        OpenLayoutPicker{LayoutOperation::kMoveWindow},
        SwapPanes{pane("%1"), pane("%2")},
        SelectLayout{window(), tmux::Layout::kTiled},
        OpenManagementInput{InputOperation::kNewSession},
        AttachSelectedSession{},
        SwitchSelectedSession{},
        KillSelectedSession{},
        AttachSession{.session = session()},
        SwitchSession{.target = window()},
        NewSession{.session = session("scratch"), .path = "/repo", .detached = true},
        RenameSession{.session = session("old"), .new_name = session("new")},
        KillSession{.session = session("old")},
        SwitchSelectedWindow{},
        KillSelectedWindow{},
        NewWindow{.session = session(), .name = "logs", .path = "/repo"},
        RenameWindow{.window = window(), .name = "server"},
        KillWindow{.window = window()},
        SwapWindows{.lhs = window("@7"), .rhs = window("@8")},
        MoveWindow{.window = window(), .destination_session = session("ops")},
        SplitPane{.pane = pane(), .path = "/repo", .direction = tmux::SplitDirection::kVertical},
        KillPane{.pane = pane()},
        RotatePanes{.window = window(), .direction = tmux::RotateDirection::kUp},
        BreakPane{.pane = pane()},
        JoinPane{.pane = pane(), .destination = window("@9")},
        TogglePaneZoom{.pane = pane()},
        SendKeys{.pane = pane(), .keys = "make test", .enter = tmux::SendEnter::kYes},
        SwitchSelectedPane{},
        SplitSelectedPane{.direction = tmux::SplitDirection::kHorizontal},
        KillSelectedPane{},
        BreakSelectedPane{},
        ToggleSelectedPaneZoom{},
        OpenTemplatePicker{},
        MaterializeTemplate{
            .session = session("work"), .template_name = template_name(), .path = "/repo"},
        RefreshSnapshots{},
        RestoreSnapshot{.path = "/snapshots/tmux_resurrect_20260503T120000.txt"},
        DeleteSnapshot{.path = "/snapshots/tmux_resurrect_20260503T120000.txt"},
        RestoreSelectedSnapshot{},
        DeleteSelectedSnapshot{},
        ConfirmAccepted{.popup_id = "kill-session"},
        ConfirmRejected{.popup_id = "kill-session"},
        InputSubmitted{.popup_id = "rename", .value = "server"},
        PickerSubmitted{.popup_id = "template", .choice_id = "rails"},
    };
}

TEST(ActionTest, StableNamesCoverAllAlternatives) {
    const std::vector<std::string_view> expected_names = {
        "app.quit",
        "snapshots.save",
        "app.cancel_operation",
        "app.refresh",
        "app.focus_next",
        "app.focus_previous",
        "app.focus_panel",
        "app.focus_filter",
        "app.open_help",
        "app.command_prompt",
        "app.project_picker",
        "app.global_search",
        "app.layout_picker",
        "panes.swap",
        "windows.layout",
        "app.open_management_input",
        "sessions.attach_selected",
        "sessions.switch_selected",
        "sessions.kill_selected",
        "sessions.attach",
        "sessions.switch",
        "sessions.new",
        "sessions.rename",
        "sessions.kill",
        "windows.switch_selected",
        "windows.kill_selected",
        "windows.new",
        "windows.rename",
        "windows.kill",
        "windows.swap",
        "windows.move",
        "panes.split",
        "panes.kill",
        "panes.rotate",
        "panes.break",
        "panes.join",
        "panes.toggle_zoom",
        "panes.send_keys",
        "panes.switch_selected",
        "panes.split_selected",
        "panes.kill_selected",
        "panes.break_selected",
        "panes.toggle_selected_zoom",
        "templates.open_picker",
        "templates.materialize",
        "snapshots.refresh",
        "snapshots.restore",
        "snapshots.delete",
        "snapshots.restore_selected",
        "snapshots.delete_selected",
        "popups.confirm_accepted",
        "popups.confirm_rejected",
        "popups.input_submitted",
        "popups.picker_submitted",
    };
    const auto actions = sample_actions();

    ASSERT_EQ(actions.size(), std::variant_size_v<Action>);
    ASSERT_EQ(actions.size(), expected_names.size());

    std::set<std::string_view> seen;
    for (std::size_t index = 0; index < actions.size(); ++index) {
        const auto name = action_name(actions[index]);
        EXPECT_EQ(name, expected_names[index]);
        EXPECT_TRUE(seen.insert(name).second) << "duplicate action name: " << std::string{name};
    }
}

TEST(ActionTest, GroupsCoverRequiredAreas) {
    std::set<ActionGroup> groups;
    for (const auto& action : sample_actions()) {
        groups.insert(action_group(action));
    }

    EXPECT_TRUE(groups.contains(ActionGroup::kApp));
    EXPECT_TRUE(groups.contains(ActionGroup::kSessions));
    EXPECT_TRUE(groups.contains(ActionGroup::kWindows));
    EXPECT_TRUE(groups.contains(ActionGroup::kPanes));
    EXPECT_TRUE(groups.contains(ActionGroup::kTemplates));
    EXPECT_TRUE(groups.contains(ActionGroup::kSnapshots));
    EXPECT_TRUE(groups.contains(ActionGroup::kPopups));
    EXPECT_EQ(action_group_name(ActionGroup::kSessions), "sessions");
}

TEST(ActionTest, DispatcherInvokesEveryActionGroup) {
    Dispatcher dispatcher;
    std::set<ActionGroup> invoked;
    dispatcher.on<Quit>([&](const Quit& action) { invoked.insert(action_group(Action{action})); });
    dispatcher.on<AttachSession>(
        [&](const AttachSession& action) { invoked.insert(action_group(Action{action})); });
    dispatcher.on<NewWindow>(
        [&](const NewWindow& action) { invoked.insert(action_group(Action{action})); });
    dispatcher.on<SplitPane>(
        [&](const SplitPane& action) { invoked.insert(action_group(Action{action})); });
    dispatcher.on<OpenTemplatePicker>(
        [&](const OpenTemplatePicker& action) { invoked.insert(action_group(Action{action})); });
    dispatcher.on<RefreshSnapshots>(
        [&](const RefreshSnapshots& action) { invoked.insert(action_group(Action{action})); });
    dispatcher.on<ConfirmAccepted>(
        [&](const ConfirmAccepted& action) { invoked.insert(action_group(Action{action})); });

    dispatcher.dispatch(Quit{});
    dispatcher.dispatch(AttachSession{.session = session()});
    dispatcher.dispatch(NewWindow{.session = session(), .name = "logs", .path = "/repo"});
    dispatcher.dispatch(
        SplitPane{.pane = pane(), .path = "/repo", .direction = tmux::SplitDirection::kHorizontal});
    dispatcher.dispatch(OpenTemplatePicker{});
    dispatcher.dispatch(RefreshSnapshots{});
    dispatcher.dispatch(ConfirmAccepted{.popup_id = "kill-session"});

    EXPECT_EQ(invoked.size(), 7U);
    EXPECT_TRUE(invoked.contains(ActionGroup::kApp));
    EXPECT_TRUE(invoked.contains(ActionGroup::kSessions));
    EXPECT_TRUE(invoked.contains(ActionGroup::kWindows));
    EXPECT_TRUE(invoked.contains(ActionGroup::kPanes));
    EXPECT_TRUE(invoked.contains(ActionGroup::kTemplates));
    EXPECT_TRUE(invoked.contains(ActionGroup::kSnapshots));
    EXPECT_TRUE(invoked.contains(ActionGroup::kPopups));
}

TEST(ActionTest, PayloadsPreserveStrongIds) {
    const Action switch_action{SwitchSession{.target = PaneId::from_validated("%12")}};
    const auto& switch_session = std::get<SwitchSession>(switch_action);
    ASSERT_TRUE(std::holds_alternative<PaneId>(switch_session.target));
    EXPECT_EQ(std::get<PaneId>(switch_session.target).as_str(), "%12");

    const Action rename_action{
        RenameSession{.session = session("old"), .new_name = session("new")}};
    const auto& rename = std::get<RenameSession>(rename_action);
    EXPECT_EQ(rename.session.as_str(), "old");
    EXPECT_EQ(rename.new_name.as_str(), "new");

    const Action join_action{JoinPane{.pane = pane("%14"), .destination = window("@9")}};
    const auto& join = std::get<JoinPane>(join_action);
    EXPECT_EQ(join.pane.as_str(), "%14");
    EXPECT_EQ(join.destination.as_str(), "@9");

    const Action materialize_action{MaterializeTemplate{
        .session = session("work"), .template_name = template_name("rails"), .path = "/repo"}};
    const auto& materialize = std::get<MaterializeTemplate>(materialize_action);
    EXPECT_EQ(materialize.session.as_str(), "work");
    EXPECT_EQ(materialize.template_name.as_str(), "rails");
    EXPECT_EQ(materialize.path, std::filesystem::path{"/repo"});

    const Action send_action{
        SendKeys{.pane = pane("%15"), .keys = "make test", .enter = tmux::SendEnter::kYes}};
    const auto& send = std::get<SendKeys>(send_action);
    EXPECT_EQ(send.pane.as_str(), "%15");
    EXPECT_EQ(send.keys, "make test");
    EXPECT_EQ(send.enter, tmux::SendEnter::kYes);
}

}  // namespace
}  // namespace lazytmux::actions
