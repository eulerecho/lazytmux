#include <lazytmux/app.hpp>
#include <lazytmux/snapshots/ops.hpp>

#include <algorithm>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace lazytmux {
namespace {

std::optional<PanelKind> panel_kind_for(std::string_view id) {
    if (id == "status") {
        return PanelKind::kStatus;
    }
    if (id == "sessions") {
        return PanelKind::kSessions;
    }
    if (id == "windows") {
        return PanelKind::kWindows;
    }
    if (id == "panes") {
        return PanelKind::kPanes;
    }
    if (id == "snapshots") {
        return PanelKind::kSnapshots;
    }
    if (id == "main") {
        return PanelKind::kMain;
    }
    return std::nullopt;
}

Result<void> remember_first_error(std::optional<Error>& first_error, Result<void> result) {
    if (!result.has_value() && !first_error.has_value()) {
        first_error = std::move(result).error();
    }
    return {};
}

bool is_up_key(const ui::Key& key) {
    return key == ui::Key::character('k') || key == ui::Key::named(ui::KeyCode::kArrowUp);
}

bool is_down_key(const ui::Key& key) {
    return key == ui::Key::character('j') || key == ui::Key::named(ui::KeyCode::kArrowDown);
}

bool is_parent_focus_key(const ui::Key& key) {
    return key == ui::Key::character('h') || key == ui::Key::named(ui::KeyCode::kArrowLeft);
}

bool is_child_focus_key(const ui::Key& key) {
    return key == ui::Key::character('l') || key == ui::Key::named(ui::KeyCode::kArrowRight);
}

constexpr int kStatusPanelHeight = 4;
constexpr int kSidebarListPanelHeight = 6;

ftxui::Element render_status_summary(const AppState& state) {
    std::string target = "<no session>";
    if (state.selected_session().has_value()) {
        target = std::string{state.selected_session()->as_str()};
    } else if (!state.sessions().empty()) {
        target = std::string{state.sessions().front().name.as_str()};
    }

    std::vector<ftxui::Element> rows;
    rows.push_back(ftxui::text("lazytmux -> " + target));
    if (state.server_info().has_value()) {
        rows.push_back(
            ftxui::text("sessions: " + std::to_string(state.server_info()->session_count)) |
            ftxui::dim);
    }
    return ftxui::vbox(std::move(rows));
}

ui::PanelLayoutRenderer lazygit_panel_layout(const config::Theme& theme,
                                             std::function<std::string()> main_title_provider) {
    return [theme, main_title_provider = std::move(main_title_provider)](
               std::vector<ui::RenderedPanel> panels) {
        auto take = [&](std::string_view id) -> ftxui::Element {
            const auto it = std::ranges::find_if(
                panels, [&](const ui::RenderedPanel& panel) { return panel.id.as_str() == id; });
            if (it == panels.end()) {
                return ftxui::text("");
            }
            return std::move(it->element);
        };

        auto focused = [&](std::string_view id) {
            const auto it = std::ranges::find_if(
                panels, [&](const ui::RenderedPanel& panel) { return panel.id.as_str() == id; });
            return it != panels.end() && it->focused;
        };

        auto windowed = [&](std::string_view title, std::string_view id) {
            const bool is_focused = focused(id);
            auto title_element =
                ftxui::text(std::string{title}) |
                ftxui::color(ui::theme_color(is_focused ? theme.focus_title : theme.header_text));
            auto border_color =
                ui::theme_color(is_focused ? theme.focus_border : theme.border_accent);
            return ui::render_titled_border(
                std::move(title_element), take(id) | ftxui::flex, border_color, theme.border_style);
        };

        auto footer = ftxui::hbox({
                          ftxui::text("Focus: tab/0-5"),
                          ftxui::text(" | "),
                          ftxui::text("Move: j/k"),
                          ftxui::text(" | "),
                          ftxui::text("Drill: l/right"),
                          ftxui::text(" | "),
                          ftxui::text("Back: h/left"),
                          ftxui::text(" | "),
                          ftxui::text("Filter: f"),
                          ftxui::text(" | "),
                          ftxui::text("Quit: q"),
                          ftxui::text(" | "),
                          ftxui::text("?: help"),
                      }) |
                      ftxui::color(ui::theme_color(theme.status_text));

        auto sidebar = ftxui::vbox({
                           windowed("[1]-Status", "status") |
                               ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, kStatusPanelHeight),
                           windowed("[2]-Sessions", "sessions") |
                               ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, kSidebarListPanelHeight),
                           windowed("[3]-Windows", "windows") |
                               ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, kSidebarListPanelHeight),
                           windowed("[4]-Panes", "panes") |
                               ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, kSidebarListPanelHeight),
                           windowed("[5]-Snapshots", "snapshots") | ftxui::flex,
                       }) |
                       ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 44);

        auto main_title = main_title_provider ? main_title_provider() : std::string{"Pane Capture"};
        if (main_title.empty()) {
            main_title = "Pane Capture";
        }

        return ftxui::vbox({
            ftxui::hbox({
                std::move(sidebar),
                windowed("[0]-" + main_title, "main") | ftxui::flex,
            }) | ftxui::flex,
            std::move(footer),
        });
    };
}

}  // namespace

App::App(AppDependencies dependencies)
    : dependencies_(std::move(dependencies)),
      keymap_(keybinds::default_keymap()),
      handler_(state_,
               actions::ActionHandlerDependencies{
                   .tmux_runner = dependencies_.tmux_runner,
                   .run_config = dependencies_.run_config,
                   .now_ms = 0,
                   .safety_context =
                       {
                           .tmux_ancestor_count = dependencies_.tmux_ancestor_count,
                           .current_pane = dependencies_.current_pane,
                       },
               }),
      status_(state_, dependencies_.tmux_runner, dependencies_.run_config),
      sessions_(state_, dependencies_.tmux_runner, dependencies_.run_config),
      windows_(state_, dependencies_.tmux_runner, dependencies_.run_config),
      panes_(state_, dependencies_.tmux_runner, dependencies_.run_config),
      snapshots_(state_, dependencies_.snapshot_lister),
      main_view_(state_,
                 dependencies_.tmux_runner,
                 dependencies_.run_config,
                 views::MainViewConfig{.current_pane = dependencies_.current_pane}) {
    state_.theme = dependencies_.theme;
    shell_.set_theme(dependencies_.theme);
    if (dependencies_.template_materializer) {
        handler_.set_template_materializer(std::move(dependencies_.template_materializer));
    }
    handler_.set_snapshot_restorer(
        [this](const actions::RestoreSnapshot& action) { return start_snapshot_restore(action); });
    if (dependencies_.snapshot_deleter) {
        handler_.set_snapshot_deleter(std::move(dependencies_.snapshot_deleter));
    }
    if (dependencies_.frecency_index.has_value()) {
        sessions_.set_frecency_index(*dependencies_.frecency_index, dependencies_.frecency_now);
    }
    register_panels();
}

Result<void> App::refresh_all() {
    std::optional<Error> first_error;
    (void)remember_first_error(first_error, status_.refresh());
    (void)remember_first_error(first_error, sessions_.refresh());
    (void)remember_first_error(first_error, windows_.refresh());
    (void)remember_first_error(first_error, panes_.refresh());
    // An unavailable optional snapshot directory must not block tmux management.
    (void)snapshots_.refresh();
    (void)remember_first_error(first_error, main_view_.refresh());
    if (first_error.has_value()) {
        return std::unexpected(std::move(*first_error));
    }
    return {};
}

bool App::handle_key(const ui::Key& key, std::int64_t now_ms) {
    if (confirm_popup_ != nullptr) {
        (void)handle_confirmation_key(key, now_ms);
        return true;
    }
    if (input_popup_ != nullptr) {
        (void)handle_input_key(key, now_ms);
        return true;
    }
    if (help_popup_ != nullptr) {
        (void)handle_help_key(key, now_ms);
        return true;
    }
    const bool filtering = focused_filter_active();
    if (!filtering) {
        if (auto action = keymap_.handle_key(active_scope(), key, now_ms); action.has_value()) {
            (void)handle_action(*action, now_ms);
            return true;
        }
    }

    if (focus_related_panel(key)) {
        return true;
    }

    const auto previous_session = state_.selected_session();
    const auto previous_window = state_.selected_window();
    const auto previous_pane = state_.selected_pane();
    const auto previous_snapshot_revision = snapshots_.revision();
    const bool handled = shell_.handle_key(selection_navigation_key(key), now_ms);
    if (previous_session != state_.selected_session()) {
        (void)refresh_selection_dependents(PanelKind::kSessions);
        return true;
    }
    if (previous_window != state_.selected_window()) {
        (void)refresh_selection_dependents(PanelKind::kWindows);
        return true;
    }
    if (previous_pane != state_.selected_pane()) {
        (void)refresh_selection_dependents(PanelKind::kPanes);
        return true;
    }
    if (previous_snapshot_revision != snapshots_.revision()) {
        return true;
    }
    return handled || filtering;
}

Result<void> App::handle_action(const actions::Action& action, std::int64_t now_ms) {
    handler_.set_now_ms(now_ms);
    return dispatch_app_action(action, now_ms);
}

void App::tick(std::int64_t now_ms) {
    for (auto& warning : dependencies_.startup_warnings) {
        push_notification(ui::NotificationRequest{
            .text = std::move(warning),
            .severity = ui::NotificationSeverity::kWarning,
            .created_ms = now_ms,
            .ttl_ms = 10000,
            .tag = std::nullopt,
        });
    }
    dependencies_.startup_warnings.clear();
    shell_.tick(now_ms);
    poll_snapshot_restore(now_ms);
}

ftxui::Element App::render(int width, int height) const {
    auto base = shell_.render(width, height);
    if (confirm_popup_ != nullptr) {
        return ftxui::dbox({
            std::move(base),
            confirm_popup_->render(true) | ftxui::center,
        });
    }
    if (input_popup_ != nullptr) {
        return ftxui::dbox({
            std::move(base),
            input_popup_->render(true) | ftxui::center,
        });
    }
    if (help_popup_ != nullptr) {
        return ftxui::dbox({
            std::move(base),
            help_popup_->render(true) | ftxui::center,
        });
    }
    return base;
}

AppState& App::state() noexcept {
    return state_;
}

const AppState& App::state() const noexcept {
    return state_;
}

ui::App& App::shell() noexcept {
    return shell_;
}

const ui::App& App::shell() const noexcept {
    return shell_;
}

const std::optional<actions::ExitRequest>& App::exit_request() const noexcept {
    return exit_request_;
}

bool App::quit_requested() const noexcept {
    return quit_requested_ || shell_.quit_requested();
}

void App::register_panels() {
    shell_.register_panel(ui::PanelSpec{
        .id = ui::PanelId{"status"},
        .render = [this](bool) { return render_status_summary(state_); },
        .handle_key = [this](const ui::Key& key) { return status_.handle_key(key); },
    });
    shell_.register_panel(ui::PanelSpec{
        .id = ui::PanelId{"sessions"},
        .render = [this](bool focused) { return sessions_.render_body(focused); },
        .handle_key = [this](const ui::Key& key) { return sessions_.handle_key(key); },
    });
    shell_.register_panel(ui::PanelSpec{
        .id = ui::PanelId{"windows"},
        .render = [this](bool focused) { return windows_.render_body(focused); },
        .handle_key = [this](const ui::Key& key) { return windows_.handle_key(key); },
    });
    shell_.register_panel(ui::PanelSpec{
        .id = ui::PanelId{"panes"},
        .render = [this](bool focused) { return panes_.render_body(focused); },
        .handle_key = [this](const ui::Key& key) { return panes_.handle_key(key); },
    });
    shell_.register_panel(ui::PanelSpec{
        .id = ui::PanelId{"snapshots"},
        .render = [this](bool focused) { return snapshots_.render_body(focused); },
        .handle_key = [this](const ui::Key& key) { return snapshots_.handle_key(key); },
    });
    shell_.register_panel(ui::PanelSpec{
        .id = ui::PanelId{"main"},
        .render = [this](bool) { return main_view_.render_body(main_view_context()); },
        .handle_key = [](const ui::Key&) -> std::optional<ui::Action> { return std::nullopt; },
    });
    shell_.set_panel_layout(lazygit_panel_layout(
        state_.theme, [this] { return main_view_.title(main_view_context()); }));
}

ui::KeyScope App::active_scope() const {
    if (confirm_popup_ != nullptr) {
        return ui::KeyScope{"popup:" + confirmation_request_->id};
    }
    if (input_popup_ != nullptr) {
        return ui::KeyScope{"popup:input"};
    }
    if (help_popup_ != nullptr) {
        return ui::KeyScope{"popup:help"};
    }
    if (const auto current = shell_.focus().current(); current.has_value()) {
        return ui::KeyScope{std::string{current->as_str()}};
    }
    return ui::KeyScope::global();
}

bool App::enter_focused_filter() {
    const auto kind = focused_panel_kind();
    if (!kind.has_value() || *kind == PanelKind::kStatus || *kind == PanelKind::kMain) {
        return false;
    }
    state_.filter(*kind).enter();
    return true;
}

std::optional<PanelKind> App::focused_panel_kind() const {
    const auto current = shell_.focus().current();
    if (!current.has_value()) {
        return std::nullopt;
    }
    return panel_kind_for(current->as_str());
}

bool App::focused_filter_active() const {
    const auto kind = focused_panel_kind();
    if (!kind.has_value() || *kind == PanelKind::kStatus || *kind == PanelKind::kMain) {
        return false;
    }
    return state_.filter(*kind).is_active();
}

bool App::focus_related_panel(const ui::Key& key) {
    if (focused_filter_active()) {
        return false;
    }
    const auto kind = focused_panel_kind();
    if (!kind.has_value()) {
        return false;
    }

    auto target = std::optional<std::string>{};
    if (is_child_focus_key(key)) {
        switch (*kind) {
            case PanelKind::kSessions:
                target = "windows";
                break;
            case PanelKind::kWindows:
                target = "panes";
                break;
            case PanelKind::kPanes:
                target = "main";
                break;
            case PanelKind::kStatus:
            case PanelKind::kSnapshots:
            case PanelKind::kMain:
            case PanelKind::kCount:
                break;
        }
    } else if (is_parent_focus_key(key)) {
        switch (*kind) {
            case PanelKind::kWindows:
                target = "sessions";
                break;
            case PanelKind::kPanes:
                target = "windows";
                break;
            case PanelKind::kMain:
                target = "panes";
                break;
            case PanelKind::kStatus:
            case PanelKind::kSessions:
            case PanelKind::kSnapshots:
            case PanelKind::kCount:
                break;
        }
    }

    return target.has_value() && shell_.focus().focus(ui::PanelId{std::move(*target)});
}

ui::Key App::selection_navigation_key(const ui::Key& key) const {
    if (focused_filter_active()) {
        return key;
    }
    if (is_down_key(key)) {
        return ui::Key::named(ui::KeyCode::kArrowDown);
    }
    if (is_up_key(key)) {
        return ui::Key::named(ui::KeyCode::kArrowUp);
    }
    return key;
}

Result<void> App::refresh_selection_dependents(PanelKind changed_panel) {
    std::optional<Error> first_error;
    switch (changed_panel) {
        case PanelKind::kSessions:
            (void)remember_first_error(first_error, windows_.refresh());
            (void)remember_first_error(first_error, panes_.refresh());
            (void)remember_first_error(first_error, main_view_.refresh());
            break;
        case PanelKind::kWindows:
            (void)remember_first_error(first_error, panes_.refresh());
            (void)remember_first_error(first_error, main_view_.refresh());
            break;
        case PanelKind::kPanes:
            (void)remember_first_error(first_error, main_view_.refresh());
            break;
        case PanelKind::kStatus:
        case PanelKind::kSnapshots:
        case PanelKind::kMain:
        case PanelKind::kCount:
            break;
    }
    if (first_error.has_value()) {
        return std::unexpected(std::move(*first_error));
    }
    return {};
}

views::MainViewContext App::main_view_context() const {
    auto context = views::MainViewContext{
        .source = focused_panel_kind().value_or(PanelKind::kMain),
        .snapshot_path = std::nullopt,
        .snapshot_date = std::nullopt,
    };
    if (context.source == PanelKind::kSnapshots) {
        context.snapshot_path = snapshots_.selected_snapshot();
        context.snapshot_date = snapshots_.selected_date();
    }
    return context;
}

Result<void> App::dispatch_app_action(const actions::Action& action, std::int64_t now_ms) {
    if (restore_worker_.has_value() && (std::holds_alternative<actions::Quit>(action) ||
                                        std::holds_alternative<actions::AttachSession>(action) ||
                                        std::holds_alternative<actions::SwitchSession>(action) ||
                                        std::holds_alternative<actions::DeleteSnapshot>(action))) {
        return fail_app_action("Wait for snapshot restore to finish (up to 120 seconds)", now_ms);
    }
    return std::visit(
        [&](const auto& concrete) -> Result<void> {
            using T = std::decay_t<decltype(concrete)>;
            if constexpr (std::is_same_v<T, actions::Quit>) {
                quit_requested_ = true;
                return {};
            } else if constexpr (std::is_same_v<T, actions::OpenManagementInput>) {
                return open_management_input(concrete.operation, now_ms);
            } else if constexpr (std::is_same_v<T, actions::Refresh>) {
                return refresh_all();
            } else if constexpr (std::is_same_v<T, actions::FocusNext>) {
                (void)shell_.focus().next();
                return {};
            } else if constexpr (std::is_same_v<T, actions::FocusPrevious>) {
                (void)shell_.focus().prev();
                return {};
            } else if constexpr (std::is_same_v<T, actions::FocusPanel>) {
                (void)shell_.focus().focus(ui::PanelId{concrete.panel_id});
                return {};
            } else if constexpr (std::is_same_v<T, actions::FocusFilter>) {
                (void)enter_focused_filter();
                return {};
            } else if constexpr (std::is_same_v<T, actions::OpenHelp>) {
                open_help();
                return {};
            } else if constexpr (std::is_same_v<T, actions::OpenTemplatePicker>) {
                open_template_input();
                return {};
            } else if constexpr (std::is_same_v<T, actions::AttachSession>) {
                return dispatch_handler_action(action, concrete.session, now_ms);
            } else if constexpr (std::is_same_v<T, actions::SwitchSession>) {
                if (!dependencies_.inside_tmux) {
                    return fail_app_action(
                        "Switch needs a client on this server; use Enter in Sessions to attach",
                        now_ms);
                }
                return dispatch_handler_action(action, visit_session_for(concrete), now_ms);
            } else if constexpr (std::is_same_v<T, actions::AttachSelectedSession>) {
                if (!state_.selected_session().has_value()) {
                    return fail_app_action("No selected session", now_ms);
                }
                if (dependencies_.inside_tmux) {
                    return dispatch_app_action(
                        actions::SwitchSession{.target = *state_.selected_session()}, now_ms);
                }
                return dispatch_app_action(
                    actions::AttachSession{.session = *state_.selected_session()}, now_ms);
            } else if constexpr (std::is_same_v<T, actions::SwitchSelectedSession>) {
                if (!state_.selected_session().has_value()) {
                    return fail_app_action("No selected session", now_ms);
                }
                return dispatch_app_action(
                    actions::SwitchSession{.target = *state_.selected_session()}, now_ms);
            } else if constexpr (std::is_same_v<T, actions::KillSelectedSession>) {
                if (!state_.selected_session().has_value()) {
                    return fail_app_action("No selected session", now_ms);
                }
                return dispatch_app_action(
                    actions::KillSession{.session = *state_.selected_session()}, now_ms);
            } else if constexpr (std::is_same_v<T, actions::SwitchSelectedWindow>) {
                if (!state_.selected_window().has_value()) {
                    return fail_app_action("No selected window", now_ms);
                }
                return dispatch_app_action(
                    actions::SwitchSession{.target = *state_.selected_window()}, now_ms);
            } else if constexpr (std::is_same_v<T, actions::KillSelectedWindow>) {
                if (!state_.selected_window().has_value()) {
                    return fail_app_action("No selected window", now_ms);
                }
                return dispatch_app_action(actions::KillWindow{.window = *state_.selected_window()},
                                           now_ms);
            } else if constexpr (std::is_same_v<T, actions::SwitchSelectedPane>) {
                if (!state_.selected_pane().has_value()) {
                    return fail_app_action("No selected pane", now_ms);
                }
                return dispatch_app_action(
                    actions::SwitchSession{.target = *state_.selected_pane()}, now_ms);
            } else if constexpr (std::is_same_v<T, actions::SplitSelectedPane>) {
                if (!state_.selected_pane().has_value()) {
                    return fail_app_action("No selected pane", now_ms);
                }
                return dispatch_app_action(
                    actions::SplitPane{
                        .pane = *state_.selected_pane(),
                        .path = selected_pane_path(),
                        .direction = concrete.direction,
                    },
                    now_ms);
            } else if constexpr (std::is_same_v<T, actions::KillSelectedPane>) {
                if (!state_.selected_pane().has_value()) {
                    return fail_app_action("No selected pane", now_ms);
                }
                return dispatch_app_action(actions::KillPane{.pane = *state_.selected_pane()},
                                           now_ms);
            } else if constexpr (std::is_same_v<T, actions::BreakSelectedPane>) {
                if (!state_.selected_pane().has_value()) {
                    return fail_app_action("No selected pane", now_ms);
                }
                return dispatch_app_action(actions::BreakPane{.pane = *state_.selected_pane()},
                                           now_ms);
            } else if constexpr (std::is_same_v<T, actions::ToggleSelectedPaneZoom>) {
                if (!state_.selected_pane().has_value()) {
                    return fail_app_action("No selected pane", now_ms);
                }
                return dispatch_app_action(actions::TogglePaneZoom{.pane = *state_.selected_pane()},
                                           now_ms);
            } else if constexpr (std::is_same_v<T, actions::RestoreSelectedSnapshot>) {
                auto selected = snapshots_.selected_snapshot();
                if (!selected.has_value()) {
                    return fail_app_action("No selected snapshot", now_ms);
                }
                return dispatch_app_action(actions::RestoreSnapshot{.path = *selected}, now_ms);
            } else if constexpr (std::is_same_v<T, actions::DeleteSelectedSnapshot>) {
                auto selected = snapshots_.selected_snapshot();
                if (!selected.has_value()) {
                    return fail_app_action("No selected snapshot", now_ms);
                }
                return dispatch_app_action(actions::DeleteSnapshot{.path = *selected}, now_ms);
            } else {
                return dispatch_handler_action(action, std::nullopt, now_ms);
            }
        },
        action);
}

Result<void> App::fail_app_action(std::string message, std::int64_t now_ms) {
    push_notification(ui::NotificationRequest{
        .text = message,
        .severity = ui::NotificationSeverity::kError,
        .created_ms = now_ms,
        .ttl_ms = 6000,
        .tag = "action-error",
    });
    return std::unexpected(Error{ErrorKind::kInvalidInput, std::move(message)});
}

std::filesystem::path App::selected_pane_path() const {
    if (state_.selected_pane().has_value()) {
        const auto it = std::ranges::find_if(state_.panes(), [&](const tmux::Pane& pane) {
            return pane.id == *state_.selected_pane();
        });
        if (it != state_.panes().end() && !it->current_path.empty()) {
            return std::filesystem::path{it->current_path};
        }
    }
    return std::filesystem::current_path();
}

std::optional<tmux::SessionName> App::visit_session_for(
    const actions::SwitchSession& action) const {
    if (std::holds_alternative<tmux::SessionName>(action.target)) {
        return std::get<tmux::SessionName>(action.target);
    }
    return state_.selected_session();
}

void App::record_session_visit(const tmux::SessionName& session, std::int64_t now_ms) {
    if (!dependencies_.session_visit_recorder) {
        return;
    }
    auto recorded = dependencies_.session_visit_recorder(session);
    if (!recorded.has_value()) {
        push_notification(ui::NotificationRequest{
            .text = "Frecency update failed: " + std::string{recorded.error().message()},
            .severity = ui::NotificationSeverity::kError,
            .created_ms = now_ms,
            .ttl_ms = 6000,
            .tag = "frecency",
        });
    }
}

Result<void> App::dispatch_handler_action(const actions::Action& action,
                                          std::optional<tmux::SessionName> visit_session,
                                          std::int64_t now_ms) {
    auto result = handler_.handle(action);
    if (visit_session.has_value() && handler_.effects().confirmation_request.has_value()) {
        pending_visit_session_ = visit_session;
    }
    if (std::holds_alternative<actions::ConfirmAccepted>(action)) {
        visit_session = std::exchange(pending_visit_session_, std::nullopt);
    } else if (std::holds_alternative<actions::ConfirmRejected>(action)) {
        pending_visit_session_.reset();
    }
    auto effects_result = apply_handler_effects();
    if (!result.has_value()) {
        return result;
    }
    if (visit_session.has_value() && exit_request_.has_value()) {
        record_session_visit(*visit_session, now_ms);
    }
    return effects_result;
}

Result<void> App::start_snapshot_restore(const actions::RestoreSnapshot& action) {
    if (restore_worker_.has_value()) {
        return std::unexpected(Error{ErrorKind::kInvalidInput, "snapshot restore already running"});
    }

    state_.begin_snapshot_restore(action.path);
    if (dependencies_.snapshot_restorer) {
        auto result = dependencies_.snapshot_restorer(action);
        state_.finish_snapshot_restore(result);
        return result;
    }

    auto clients = tmux::list_clients(dependencies_.tmux_runner, dependencies_.run_config);
    if (!clients || clients->empty()) {
        auto failure = Result<void>{std::unexpected(
            clients ? Error{ErrorKind::kInvalidInput,
                            "Attach a client to the selected server before restoring a snapshot"}
                    : std::move(clients).error())};
        state_.finish_snapshot_restore(failure);
        return failure;
    }

    const std::vector<std::string> args{"display-message", "-p", "#{socket_path}"};
    auto socket = dependencies_.tmux_runner.run(args, dependencies_.run_config);
    if (!socket.has_value()) {
        auto failure = Result<void>{std::unexpected(std::move(socket).error())};
        state_.finish_snapshot_restore(failure);
        return failure;
    }
    while (!socket->empty() && (socket->back() == '\n' || socket->back() == '\r')) {
        socket->pop_back();
    }
    if (socket->empty()) {
        auto failure = Result<void>{
            std::unexpected(Error{ErrorKind::kInvalidInput, "tmux returned an empty socket path"})};
        state_.finish_snapshot_restore(failure);
        return failure;
    }
    snapshots::RestoreConfig config;
    config.socket_path = std::move(*socket);
    restore_worker_ = snapshots::restore_snapshot_async(action.path, std::move(config));
    return {};
}

void App::poll_snapshot_restore(std::int64_t now_ms) {
    if (restore_worker_.has_value() && restore_worker_->ready()) {
        auto result = restore_worker_->try_take();
        if (result.has_value()) {
            state_.finish_snapshot_restore(std::move(*result));
        }
        restore_worker_.reset();
    }

    auto completion = state_.take_snapshot_restore_completion();
    if (completion.has_value()) {
        publish_snapshot_restore_completion(std::move(*completion), now_ms);
    }
}

void App::publish_snapshot_restore_completion(Result<void> result, std::int64_t now_ms) {
    if (result.has_value()) {
        push_notification(ui::NotificationRequest{
            .text = "Restore complete",
            .severity = ui::NotificationSeverity::kInfo,
            .created_ms = now_ms,
            .ttl_ms = 3000,
            .tag = "snapshot",
        });
        (void)refresh_all();
        return;
    }

    push_notification(ui::NotificationRequest{
        .text = std::string{result.error().message()},
        .severity = ui::NotificationSeverity::kError,
        .created_ms = now_ms,
        .ttl_ms = 6000,
        .tag = "snapshot",
    });
}

Result<void> App::apply_handler_effects() {
    auto effects = handler_.take_effects();
    if (effects.exit_request.has_value()) {
        exit_request_ = std::move(effects.exit_request);
        quit_requested_ = true;
    }
    if (effects.confirmation_request.has_value()) {
        open_confirmation(std::move(*effects.confirmation_request));
    }
    if (effects.popup_request.has_value()) {
        push_notification(ui::NotificationRequest{
            .text = "Popup requested: " + *effects.popup_request,
            .severity = ui::NotificationSeverity::kInfo,
            .created_ms = 0,
            .ttl_ms = 3000,
            .tag = "popup",
        });
    }
    for (auto& notification : effects.notifications) {
        push_notification(std::move(notification));
    }
    if (effects.refresh_requested) {
        return refresh_all();
    }
    return {};
}

void App::open_help() {
    help_popup_ = std::make_unique<ui::popups::HelpPopup>(ui::popups::HelpPopupConfig{
        .popup =
            ui::PopupConfig{
                .id = "help",
                .title = "Keybindings",
                .cancel_enabled = true,
                .cancel_action = std::nullopt,
                .sizing = ui::PopupSizing{.width = 72, .height = 18},
                .theme = state_.theme,
            },
        .commands = keymap_.help_commands(),
        .empty_text = "No commands",
        .visible_rows = 10,
    });
}

void App::open_template_input() {
    open_input(InputKind::kTemplateName, "Materialize Template", "Template name");
}

void App::open_input(InputKind kind,
                     std::string title,
                     std::string prompt,
                     std::string initial_value) {
    input_kind_ = kind;
    input_popup_ = std::make_unique<ui::popups::InputPopup>(ui::popups::InputPopupConfig{
        .popup =
            ui::PopupConfig{
                .id = "management-input",
                .title = std::move(title),
                .cancel_enabled = true,
                .cancel_action = std::nullopt,
                .sizing = ui::PopupSizing{.width = 64, .height = 8},
                .theme = state_.theme,
            },
        .prompt = std::move(prompt),
        .initial_value = std::move(initial_value),
        .empty_submit_policy = ui::popups::EmptySubmitPolicy::kReject,
        .submit = [](std::string) -> ui::Action {
            return ui::ClosePopup{.id = "management-input"};
        },
        .completer = {},
    });
}

Result<void> App::open_management_input(actions::InputOperation operation, std::int64_t now_ms) {
    input_session_ = state_.selected_session();
    input_window_ = state_.selected_window();
    input_name_.clear();
    if (operation != actions::InputOperation::kNewSession && !input_session_.has_value()) {
        return fail_app_action("No selected session", now_ms);
    }
    switch (operation) {
        case actions::InputOperation::kNewSession:
            open_input(InputKind::kNewSessionName, "New Session", "Session name");
            break;
        case actions::InputOperation::kRenameSession:
            open_input(InputKind::kRenameSession,
                       "Rename Session",
                       "New session name",
                       std::string{input_session_->as_str()});
            break;
        case actions::InputOperation::kNewWindow:
            open_input(InputKind::kNewWindowName, "New Window", "Window name");
            break;
        case actions::InputOperation::kRenameWindow: {
            if (!input_window_.has_value()) {
                return fail_app_action("No selected window", now_ms);
            }
            const auto it = std::ranges::find(state_.windows(), *input_window_, &tmux::Window::id);
            open_input(InputKind::kRenameWindow,
                       "Rename Window",
                       "New window name",
                       it != state_.windows().end() ? it->name : "");
            break;
        }
    }
    return {};
}

void App::open_confirmation(actions::ConfirmationRequest request) {
    confirmation_request_ = std::move(request);
    confirm_popup_ = std::make_unique<ui::popups::ConfirmPopup>(ui::popups::ConfirmPopupConfig{
        .popup =
            ui::PopupConfig{
                .id = confirmation_request_->id,
                .title = confirmation_request_->title,
                .cancel_enabled = true,
                .cancel_action = std::nullopt,
                .sizing = ui::PopupSizing{.width = 64, .height = 10},
                .theme = state_.theme,
            },
        .prompt = confirmation_request_->message,
        .yes_action = ui::ClosePopup{.id = confirmation_request_->id},
        .no_action = ui::ClosePopup{.id = confirmation_request_->id},
        .initial_selection = ui::popups::ConfirmSelection::kNo,
    });
}

bool App::handle_help_key(const ui::Key& key, std::int64_t) {
    if (help_popup_ == nullptr) {
        return false;
    }
    const auto result = help_popup_->handle_key(key);
    if (!result.handled) {
        return false;
    }
    if (result.should_close || help_popup_->closed()) {
        help_popup_.reset();
    }
    return true;
}

bool App::handle_input_key(const ui::Key& key, std::int64_t now_ms) {
    if (input_popup_ == nullptr || !input_kind_.has_value()) {
        return false;
    }

    const bool submitting = key == ui::Key::named(ui::KeyCode::kEnter);
    const auto result = input_popup_->handle_key(key);
    if (!result.handled) {
        return false;
    }
    if (result.should_close || input_popup_->closed()) {
        auto value = input_popup_->value();
        const auto kind = *input_kind_;
        input_popup_.reset();
        input_kind_.reset();
        if (submitting) {
            (void)handle_input_submit(kind, std::move(value), now_ms);
        }
    }
    return true;
}

Result<void> App::handle_input_submit(InputKind kind, std::string value, std::int64_t now_ms) {
    switch (kind) {
        case InputKind::kNewSessionName: {
            auto name = tmux::SessionName::make(value);
            if (!name.has_value()) {
                return fail_app_action(std::string{name.error().message()}, now_ms);
            }
            input_name_ = std::move(value);
            open_input(InputKind::kNewSessionPath,
                       "New Session",
                       "Working directory",
                       selected_pane_path().string());
            return {};
        }
        case InputKind::kNewWindowName:
            input_name_ = std::move(value);
            open_input(InputKind::kNewWindowPath,
                       "New Window",
                       "Working directory",
                       selected_pane_path().string());
            return {};
        case InputKind::kNewSessionPath:
        case InputKind::kNewWindowPath: {
            std::error_code ec;
            if (!std::filesystem::is_directory(value, ec)) {
                return fail_app_action("Working directory does not exist: " + value, now_ms);
            }
            if (kind == InputKind::kNewWindowPath) {
                return handle_action(
                    actions::NewWindow{
                        .session = *input_session_, .name = input_name_, .path = value},
                    now_ms);
            }
            auto name = tmux::SessionName::make(input_name_);
            if (!name.has_value()) {
                return fail_app_action(std::string{name.error().message()}, now_ms);
            }
            auto result = handle_action(
                actions::NewSession{.session = *name, .path = value, .detached = true}, now_ms);
            if (result.has_value() && state_.select_session(*name)) {
                return refresh_selection_dependents(PanelKind::kSessions);
            }
            return result;
        }
        case InputKind::kRenameSession: {
            auto name = tmux::SessionName::make(value);
            if (!name.has_value()) {
                return fail_app_action(std::string{name.error().message()}, now_ms);
            }
            auto result = handle_action(
                actions::RenameSession{.session = *input_session_, .new_name = *name}, now_ms);
            if (result.has_value() && state_.select_session(*name)) {
                return refresh_selection_dependents(PanelKind::kSessions);
            }
            return result;
        }
        case InputKind::kRenameWindow:
            return handle_action(actions::RenameWindow{.window = *input_window_, .name = value},
                                 now_ms);
        case InputKind::kTemplateName: {
            auto template_name = tmux::TemplateName::make(value);
            if (!template_name.has_value()) {
                return fail_app_action(
                    "Invalid template name: " + std::string{template_name.error().message()},
                    now_ms);
            }
            auto session = tmux::SessionName::make(value);
            if (!session.has_value()) {
                return fail_app_action("Template name cannot be used as a session name: " +
                                           std::string{session.error().message()},
                                       now_ms);
            }
            return handle_action(
                actions::MaterializeTemplate{
                    .session = std::move(*session),
                    .template_name = std::move(*template_name),
                    .path = std::filesystem::current_path(),
                },
                now_ms);
        }
    }
    return {};
}

bool App::handle_confirmation_key(const ui::Key& key, std::int64_t now_ms) {
    if (confirm_popup_ == nullptr || !confirmation_request_.has_value()) {
        return false;
    }
    const bool submitting = key == ui::Key::named(ui::KeyCode::kEnter);
    const auto selected = confirm_popup_->selected();
    const auto result = confirm_popup_->handle_key(key);
    if (!result.handled) {
        return false;
    }
    if (result.should_close || confirm_popup_->closed()) {
        const auto id = confirmation_request_->id;
        confirm_popup_.reset();
        confirmation_request_.reset();
        if (submitting && selected == ui::popups::ConfirmSelection::kYes) {
            (void)handle_action(actions::ConfirmAccepted{.popup_id = id}, now_ms);
        } else {
            (void)handle_action(actions::ConfirmRejected{.popup_id = id}, now_ms);
        }
    }
    return true;
}

void App::push_notification(ui::NotificationRequest request) {
    (void)shell_.notifications().push(std::move(request));
}

}  // namespace lazytmux
