#pragma once

#include <lazytmux/action_handlers.hpp>
#include <lazytmux/actions.hpp>
#include <lazytmux/app_state.hpp>
#include <lazytmux/keybinds.hpp>
#include <lazytmux/panels/panes.hpp>
#include <lazytmux/panels/sessions.hpp>
#include <lazytmux/panels/snapshots.hpp>
#include <lazytmux/panels/status.hpp>
#include <lazytmux/panels/windows.hpp>
#include <lazytmux/snapshots/restore.hpp>
#include <lazytmux/ui/app.hpp>
#include <lazytmux/ui/popups/confirm.hpp>
#include <lazytmux/ui/popups/help.hpp>
#include <lazytmux/ui/popups/input.hpp>
#include <lazytmux/views/main.hpp>

#include <cstdint>
#include <filesystem>
#include <ftxui/dom/elements.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <string>

/// @file
/// @brief Assembled interactive lazytmux TUI.

namespace lazytmux {

struct AppDependencies {
    using SessionVisitRecorder = std::function<Result<void>(const tmux::SessionName&)>;

    tmux::CommandRunner tmux_runner{tmux::default_command_runner()};
    tmux::RunConfig run_config;
    panels::SnapshotLister snapshot_lister{snapshots::list_snapshots};
    actions::ActionHandler::TemplateMaterializer template_materializer;
    actions::ActionHandler::SnapshotRestorer snapshot_restorer;
    actions::ActionHandler::SnapshotDeleter snapshot_deleter;
    SessionVisitRecorder session_visit_recorder;
    bool inside_tmux{};
    std::optional<tmux::PaneId> current_pane;
    /// @brief Number of tmux ancestors; two or more requires switch confirmation.
    std::uint32_t tmux_ancestor_count{};
    /// @brief Persisted ranking loaded at startup; absent on a recoverable load error.
    std::optional<frecency::Index> frecency_index{};
    /// @brief Unix time used to score the loaded ranking.
    std::int64_t frecency_now{};
    /// @brief Recoverable startup problems displayed on the first UI tick.
    std::vector<std::string> startup_warnings{};
    /// @brief Palette and borders loaded from the user's configuration.
    config::Theme theme{};
};

class App {
public:
    explicit App(AppDependencies dependencies = {});

    [[nodiscard]] Result<void> refresh_all();
    [[nodiscard]] bool handle_key(const ui::Key& key, std::int64_t now_ms);
    [[nodiscard]] Result<void> handle_action(const actions::Action& action, std::int64_t now_ms);
    void tick(std::int64_t now_ms);
    [[nodiscard]] ftxui::Element render(int width, int height) const;

    [[nodiscard]] AppState& state() noexcept;
    [[nodiscard]] const AppState& state() const noexcept;
    [[nodiscard]] ui::App& shell() noexcept;
    [[nodiscard]] const ui::App& shell() const noexcept;
    [[nodiscard]] const std::optional<actions::ExitRequest>& exit_request() const noexcept;
    [[nodiscard]] bool quit_requested() const noexcept;

private:
    enum class InputKind {
        kTemplateName,
        kNewSessionName,
        kNewSessionPath,
        kRenameSession,
        kNewWindowName,
        kNewWindowPath,
        kRenameWindow,
    };

    void register_panels();
    [[nodiscard]] ui::KeyScope active_scope() const;
    [[nodiscard]] bool enter_focused_filter();
    [[nodiscard]] std::optional<PanelKind> focused_panel_kind() const;
    [[nodiscard]] bool focused_filter_active() const;
    [[nodiscard]] bool focus_related_panel(const ui::Key& key);
    [[nodiscard]] ui::Key selection_navigation_key(const ui::Key& key) const;
    [[nodiscard]] Result<void> refresh_selection_dependents(PanelKind changed_panel);
    [[nodiscard]] views::MainViewContext main_view_context() const;

    [[nodiscard]] Result<void> dispatch_app_action(const actions::Action& action,
                                                   std::int64_t now_ms);
    [[nodiscard]] Result<void> fail_app_action(std::string message, std::int64_t now_ms);
    [[nodiscard]] std::filesystem::path selected_pane_path() const;
    [[nodiscard]] std::optional<tmux::SessionName> visit_session_for(
        const actions::SwitchSession& action) const;
    void record_session_visit(const tmux::SessionName& session, std::int64_t now_ms);
    [[nodiscard]] Result<void> dispatch_handler_action(
        const actions::Action& action,
        std::optional<tmux::SessionName> visit_session,
        std::int64_t now_ms);
    [[nodiscard]] Result<void> start_snapshot_restore(const actions::RestoreSnapshot& action);
    void poll_snapshot_restore(std::int64_t now_ms);
    void publish_snapshot_restore_completion(Result<void> result, std::int64_t now_ms);
    [[nodiscard]] Result<void> apply_handler_effects();
    void open_help();
    void open_template_input();
    void open_input(InputKind kind,
                    std::string title,
                    std::string prompt,
                    std::string initial_value = {});
    [[nodiscard]] Result<void> open_management_input(actions::InputOperation operation,
                                                     std::int64_t now_ms);
    void open_confirmation(actions::ConfirmationRequest request);
    [[nodiscard]] bool handle_help_key(const ui::Key& key, std::int64_t now_ms);
    [[nodiscard]] bool handle_input_key(const ui::Key& key, std::int64_t now_ms);
    [[nodiscard]] Result<void> handle_input_submit(InputKind kind,
                                                   std::string value,
                                                   std::int64_t now_ms);
    [[nodiscard]] bool handle_confirmation_key(const ui::Key& key, std::int64_t now_ms);
    void push_notification(ui::NotificationRequest request);

    AppState state_;
    AppDependencies dependencies_;
    keybinds::KeyMap keymap_;
    actions::ActionHandler handler_;
    panels::StatusPanel status_;
    panels::SessionsPanel sessions_;
    panels::WindowsPanel windows_;
    panels::PanesPanel panes_;
    panels::SnapshotsPanel snapshots_;
    views::MainView main_view_;
    ui::App shell_;
    std::unique_ptr<ui::popups::HelpPopup> help_popup_;
    std::unique_ptr<ui::popups::InputPopup> input_popup_;
    std::unique_ptr<ui::popups::ConfirmPopup> confirm_popup_;
    std::optional<snapshots::RestoreWorker> restore_worker_;
    std::optional<actions::ConfirmationRequest> confirmation_request_;
    std::optional<InputKind> input_kind_;
    std::optional<tmux::SessionName> input_session_;
    std::optional<tmux::WindowId> input_window_;
    std::string input_name_;
    std::optional<actions::ExitRequest> exit_request_;
    std::optional<tmux::SessionName> pending_visit_session_;
    bool quit_requested_{};
};

}  // namespace lazytmux
