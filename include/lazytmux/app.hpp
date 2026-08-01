#pragma once

#include <lazytmux/action_handlers.hpp>
#include <lazytmux/actions.hpp>
#include <lazytmux/app_state.hpp>
#include <lazytmux/io/task.hpp>
#include <lazytmux/keybinds.hpp>
#include <lazytmux/panels/panes.hpp>
#include <lazytmux/panels/sessions.hpp>
#include <lazytmux/panels/snapshots.hpp>
#include <lazytmux/panels/status.hpp>
#include <lazytmux/panels/windows.hpp>
#include <lazytmux/snapshots/restore.hpp>
#include <lazytmux/tmux/query_cache.hpp>
#include <lazytmux/ui/app.hpp>
#include <lazytmux/ui/popups/confirm.hpp>
#include <lazytmux/ui/popups/help.hpp>
#include <lazytmux/ui/popups/input.hpp>
#include <lazytmux/ui/popups/list_picker.hpp>
#include <lazytmux/views/main.hpp>
#include <lazytmux/zoxide.hpp>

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
    /// @brief Optional save implementation, receiving cancellation from the UI.
    std::function<Result<void>(std::stop_token)> snapshot_saver{};
    /// @brief Valid configured templates shown in the TUI picker.
    config::Templates templates{};
    /// @brief Optional directory discovery, run once in the background at startup.
    std::function<Result<std::vector<zoxide::Entry>>(std::stop_token)> directory_loader{};
    /// @brief Enable asynchronous cached reads and periodic refresh in the interactive TUI.
    bool live_updates{};
    /// @brief Optional cancellable snapshot listing used by the live UI.
    std::function<Result<std::vector<snapshots::Snapshot>>(std::stop_token)> snapshot_loader{};
    /// @brief Shortcut configuration, validated against the full default map.
    std::map<std::string, std::string> keys{};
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
        kCommand,
        kProjectPath,
        kProjectName,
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
    void open_project_picker();
    void open_directory_picker();
    void open_project_name(std::string path);
    void open_picker(std::string title,
                     std::vector<ui::popups::Choice<std::string>> choices,
                     std::function<Result<void>(std::string, std::int64_t)> submit);
    [[nodiscard]] bool handle_picker_key(const ui::Key& key, std::int64_t now_ms);
    void refresh_workspace();
    void open_global_search();
    [[nodiscard]] Result<void> open_layout_picker(actions::LayoutOperation operation,
                                                  std::int64_t now_ms);
    [[nodiscard]] std::vector<ui::popups::Choice<std::string>> workspace_choices() const;
    void update_search_preview();
    [[nodiscard]] Result<void> jump_to(std::string value, std::int64_t now_ms);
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
    [[nodiscard]] Result<std::vector<snapshots::Snapshot>> read_snapshot_list();

    AppState state_;
    AppDependencies dependencies_;
    std::unique_ptr<tmux::QueryCache> query_cache_;
    tmux::CommandRunner query_runner_;
    std::uint64_t query_revision_{};
    std::int64_t next_live_refresh_{};
    std::chrono::steady_clock::time_point next_snapshot_refresh_{};
    std::optional<Result<std::vector<snapshots::Snapshot>>> snapshot_cache_;
    std::optional<Result<std::vector<snapshots::Snapshot>>> snapshot_pending_;
    std::unique_ptr<io::Task> snapshot_list_worker_;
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
    std::unique_ptr<ui::popups::ListPickerPopup<std::string>> picker_popup_;
    std::function<Result<void>(std::string, std::int64_t)> picker_submit_;
    bool global_search_open_{};
    std::optional<actions::LayoutOperation> layout_picker_;
    std::optional<tmux::WindowId> layout_window_;
    std::optional<tmux::PaneId> layout_pane_;
    std::vector<tmux::Window> all_windows_;
    std::vector<tmux::Pane> all_panes_;
    std::string search_preview_;
    std::optional<tmux::PaneId> preview_pane_;
    std::optional<tmux::TemplateName> project_template_;
    std::filesystem::path project_path_;
    std::vector<zoxide::Entry> directories_;
    bool directories_ready_{};
    std::unique_ptr<io::Task> directory_worker_;
    std::optional<snapshots::RestoreWorker> restore_worker_;
    std::unique_ptr<io::Task> save_worker_;
    std::optional<actions::Action> after_operation_;
    std::optional<actions::ConfirmationRequest> confirmation_request_;
    std::optional<InputKind> input_kind_;
    std::optional<tmux::SessionName> input_session_;
    std::optional<tmux::WindowId> input_window_;
    std::string input_name_;
    std::optional<actions::ExitRequest> exit_request_;
    std::optional<tmux::SessionName> pending_session_selection_;
    std::optional<tmux::SessionName> pending_visit_session_;
    bool quit_requested_{};
    mutable int render_width_{100};
    mutable int render_height_{30};
    std::vector<std::string> command_history_;
    std::size_t history_position_{};
    std::string history_draft_;
    std::string completion_value_;
    std::vector<std::string> completions_;
    std::size_t completion_position_{};
};

}  // namespace lazytmux
