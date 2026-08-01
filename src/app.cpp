#include <lazytmux/ansi.hpp>
#include <lazytmux/app.hpp>
#include <lazytmux/cmdmode/action.hpp>
#include <lazytmux/cmdmode/parse.hpp>
#include <lazytmux/snapshots/ops.hpp>
#include <lazytmux/snapshots/save.hpp>

#include <algorithm>
#include <array>
#include <expected>
#include <filesystem>
#include <functional>
#include <map>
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
                                             std::function<std::string()> main_title_provider,
                                             std::function<std::pair<int, int>()> dimensions,
                                             std::string shortcuts,
                                             std::map<std::string, std::string> focus_keys) {
    return [theme,
            main_title_provider = std::move(main_title_provider),
            dimensions = std::move(dimensions),
            shortcuts = std::move(shortcuts),
            focus_keys = std::move(focus_keys)](std::vector<ui::RenderedPanel> panels) {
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
            const auto binding = focus_keys.find(std::string{id});
            const auto heading = binding == focus_keys.end()
                                     ? std::string{title}
                                     : "[" + binding->second + "]-" + std::string{title};
            auto title_element =
                ftxui::text(heading) |
                ftxui::color(ui::theme_color(is_focused ? theme.focus_title : theme.header_text));
            auto border_color =
                ui::theme_color(is_focused ? theme.focus_border : theme.border_accent);
            return ui::render_titled_border(
                std::move(title_element), take(id) | ftxui::flex, border_color, theme.border_style);
        };

        const auto [width, height] = dimensions();
        if (width < 100 || height < 30) {
            const auto current =
                std::ranges::find_if(panels, [](const auto& panel) { return panel.focused; });
            const std::string id =
                current != panels.end() ? std::string{current->id.as_str()} : "sessions";
            std::string tab_labels;
            for (const auto& [panel, label] :
                 std::array<std::pair<std::string_view, std::string_view>, 6>{
                     {{"main", "View"},
                      {"status", "Status"},
                      {"sessions", "Sessions"},
                      {"windows", "Windows"},
                      {"panes", "Panes"},
                      {"snapshots", "Saved"}}}) {
                if (!tab_labels.empty()) {
                    tab_labels += "  ";
                }
                if (const auto key = focus_keys.find(std::string{panel}); key != focus_keys.end()) {
                    tab_labels += key->second + " ";
                }
                tab_labels += label;
            }
            auto tabs = ftxui::text(tab_labels) | ftxui::color(ui::theme_color(theme.status_text));
            return ftxui::vbox(
                {std::move(tabs),
                 windowed(id, id) | ftxui::flex,
                 ftxui::text(shortcuts) | ftxui::color(ui::theme_color(theme.status_text))});
        }

        auto footer = ftxui::text(shortcuts) | ftxui::color(ui::theme_color(theme.status_text));

        auto sidebar = ftxui::vbox({
                           windowed("Status", "status") |
                               ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, kStatusPanelHeight),
                           windowed("Sessions", "sessions") |
                               ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, kSidebarListPanelHeight),
                           windowed("Windows", "windows") |
                               ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, kSidebarListPanelHeight),
                           windowed("Panes", "panes") |
                               ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, kSidebarListPanelHeight),
                           windowed("Snapshots", "snapshots") | ftxui::flex,
                       }) |
                       ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 44);

        auto main_title = main_title_provider ? main_title_provider() : std::string{"Pane Capture"};
        if (main_title.empty()) {
            main_title = "Pane Capture";
        }

        return ftxui::vbox({
            ftxui::hbox({
                std::move(sidebar),
                windowed(main_title, "main") | ftxui::flex,
            }) | ftxui::flex,
            std::move(footer),
        });
    };
}

}  // namespace

App::App(AppDependencies dependencies)
    : dependencies_(std::move(dependencies)),
      query_cache_(dependencies_.live_updates
                       ? std::make_unique<tmux::QueryCache>(dependencies_.tmux_runner,
                                                            dependencies_.run_config)
                       : nullptr),
      query_runner_(query_cache_ ? query_cache_->runner() : dependencies_.tmux_runner),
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
      status_(state_, query_runner_, dependencies_.run_config),
      sessions_(state_, query_runner_, dependencies_.run_config),
      windows_(state_, query_runner_, dependencies_.run_config),
      panes_(state_, query_runner_, dependencies_.run_config),
      snapshots_(state_, [this] { return read_snapshot_list(); }),
      main_view_(state_,
                 query_runner_,
                 dependencies_.run_config,
                 views::MainViewConfig{.current_pane = dependencies_.current_pane}) {
    state_.theme = dependencies_.theme;
    if (auto configured = keybinds::configured_keymap(dependencies_.keys)) {
        keymap_ = std::move(*configured);
    } else {
        dependencies_.startup_warnings.push_back(std::string{configured.error().message()} +
                                                 "; using default shortcuts");
    }
    shell_.set_theme(dependencies_.theme);
    shell_.set_minimum_size(60, 18);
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
    if (dependencies_.directory_loader) {
        directory_worker_ =
            std::make_unique<io::Task>([this](std::stop_token stop) -> Result<void> {
                auto result = dependencies_.directory_loader(stop);
                if (!result) {
                    return std::unexpected(std::move(result).error());
                }
                directories_ = std::move(*result);
                return {};
            });
    }
}

Result<void> App::refresh_all() {
    std::optional<Error> first_error;
    (void)remember_first_error(first_error, status_.refresh());
    const auto previous_session = state_.selected_session();
    (void)remember_first_error(first_error, sessions_.refresh());
    if (pending_session_selection_ && state_.select_session(*pending_session_selection_)) {
        pending_session_selection_.reset();
    }
    if (query_cache_ && previous_session != state_.selected_session()) {
        state_.replace_windows({});
        state_.replace_panes({});
    }
    const auto previous_window = state_.selected_window();
    (void)remember_first_error(first_error, windows_.refresh());
    if (query_cache_ && previous_window != state_.selected_window()) {
        state_.replace_panes({});
    }
    (void)remember_first_error(first_error, panes_.refresh());
    // An unavailable optional snapshot directory must not block tmux management.
    (void)snapshots_.refresh();
    (void)remember_first_error(first_error, main_view_.refresh());
    if (first_error.has_value()) {
        return std::unexpected(std::move(*first_error));
    }
    return {};
}

Result<std::vector<snapshots::Snapshot>> App::read_snapshot_list() {
    if (!dependencies_.live_updates) {
        return dependencies_.snapshot_lister();
    }
    if (snapshot_list_worker_) {
        if (auto result = snapshot_list_worker_->try_take()) {
            snapshot_list_worker_.reset();
            if (*result && snapshot_pending_) {
                snapshot_cache_ = std::move(snapshot_pending_);
            } else if (!*result) {
                snapshot_cache_ = std::unexpected(std::move(*result).error());
            }
            snapshot_pending_.reset();
        }
    }
    const auto now = std::chrono::steady_clock::now();
    if (!snapshot_list_worker_ && now >= next_snapshot_refresh_) {
        next_snapshot_refresh_ = now + std::chrono::seconds{5};
        snapshot_list_worker_ =
            std::make_unique<io::Task>([this](std::stop_token stop) -> Result<void> {
                snapshot_pending_ = dependencies_.snapshot_loader
                                        ? dependencies_.snapshot_loader(stop)
                                        : dependencies_.snapshot_lister();
                return {};
            });
    }
    return snapshot_cache_.value_or(Result<std::vector<snapshots::Snapshot>>{
        std::unexpected(Error{ErrorKind::kPending, "Loading snapshots"})});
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
    if (picker_popup_) {
        (void)handle_picker_key(key, now_ms);
        return true;
    }
    const bool filtering = focused_filter_active();
    if (!filtering) {
        if (auto action = keymap_.handle_key(active_scope(), key, now_ms); action.has_value()) {
            (void)handle_action(*action, now_ms);
            return true;
        }
        if (keymap_.awaiting_chord()) {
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
        pending_session_selection_.reset();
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
    if (query_cache_ && !quit_requested_) {
        const auto revision = query_cache_->revision();
        if (revision != query_revision_ || now_ms >= next_live_refresh_) {
            query_revision_ = revision;
            next_live_refresh_ = now_ms + 500;
            state_.bump_capture_refresh_token();
            (void)refresh_all();
        }
    }
    if (global_search_open_ || layout_picker_) {
        refresh_workspace();
        picker_popup_->replace_choices(workspace_choices());
        if (global_search_open_) {
            update_search_preview();
        }
    }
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
    if (directory_worker_) {
        if (auto result = directory_worker_->try_take()) {
            directories_ready_ = result->has_value();
            if (!*result && result->error().kind() != ErrorKind::kCancelled) {
                push_notification(ui::NotificationRequest{
                    .text = "Directory discovery unavailable; enter a path manually: " +
                            std::string{result->error().message()},
                    .severity = ui::NotificationSeverity::kWarning,
                    .created_ms = now_ms,
                    .ttl_ms = 6000,
                    .tag = "directories",
                });
            }
            directory_worker_.reset();
        }
    }
    if (save_worker_) {
        if (auto result = save_worker_->try_take()) {
            push_notification(ui::NotificationRequest{
                .text = *result ? "Snapshot saved" : std::string{result->error().message()},
                .severity =
                    *result ? ui::NotificationSeverity::kInfo : ui::NotificationSeverity::kError,
                .created_ms = now_ms,
                .ttl_ms = 6000,
                .tag = "snapshot",
            });
            save_worker_.reset();
            next_snapshot_refresh_ = {};
            (void)refresh_all();
        }
    }
    if (!restore_worker_ && !save_worker_ && after_operation_) {
        auto action = std::exchange(after_operation_, std::nullopt);
        (void)handle_action(*action, now_ms);
    }
}

ftxui::Element App::render(int width, int height) const {
    render_width_ = width;
    render_height_ = height;
    auto base = shell_.render(width, height);
    if (width < 60 || height < 18) {
        return base;
    }
    auto overlay = [width, height](ftxui::Element element) {
        return std::move(element) | ftxui::size(ftxui::WIDTH, ftxui::LESS_THAN, width - 2) |
               ftxui::size(ftxui::HEIGHT, ftxui::LESS_THAN, height - 2) | ftxui::center;
    };
    if (confirm_popup_ != nullptr) {
        return ftxui::dbox({
            std::move(base),
            overlay(confirm_popup_->render(true)),
        });
    }
    if (input_popup_ != nullptr) {
        return ftxui::dbox({
            std::move(base),
            overlay(input_popup_->render(true)),
        });
    }
    if (help_popup_ != nullptr) {
        return ftxui::dbox({
            std::move(base),
            overlay(help_popup_->render(true)),
        });
    }
    if (picker_popup_) {
        if (global_search_open_) {
            auto picker = picker_popup_->render(true) | ftxui::flex;
            auto preview = ui::render_titled_border(
                               ftxui::text("Pane Preview"),
                               ansi::render(search_preview_) | ftxui::yframe | ftxui::flex,
                               ui::theme_color(state_.theme.border_accent),
                               state_.theme.border_style) |
                           ftxui::flex;
            auto body =
                width >= 90
                    ? ftxui::hbox({std::move(picker), std::move(preview)})
                    : ftxui::vbox({std::move(picker) |
                                       ftxui::size(ftxui::HEIGHT, ftxui::LESS_THAN, height / 2),
                                   std::move(preview)});
            return ftxui::dbox(
                {std::move(base),
                 std::move(body) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, width - 2) |
                     ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, height - 2) |
                     ftxui::bgcolor(ftxui::Color::Default) | ftxui::clear_under | ftxui::center});
        }
        return ftxui::dbox({std::move(base), overlay(picker_popup_->render(true))});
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
    std::string shortcuts;
    for (const auto& [name, label] : std::array<std::pair<std::string_view, std::string_view>, 3>{
             {{"app.global_search", "search"}, {"app.open_help", "help"}, {"app.quit", "quit"}}}) {
        for (const auto& binding : keymap_.bindings()) {
            if (actions::action_name(binding.action) == name) {
                if (!shortcuts.empty()) {
                    shortcuts += " | ";
                }
                shortcuts += keybinds::chord_label(binding.chord) + ": " + std::string{label};
                break;
            }
        }
    }
    std::map<std::string, std::string> focus_keys;
    for (const auto& binding : keymap_.bindings()) {
        if (const auto* focus = std::get_if<actions::FocusPanel>(&binding.action)) {
            focus_keys.emplace(focus->panel_id, keybinds::chord_label(binding.chord));
        }
    }
    shell_.set_panel_layout(lazygit_panel_layout(
        state_.theme,
        [this] { return main_view_.title(main_view_context()); },
        [this] { return std::pair{render_width_, render_height_}; },
        std::move(shortcuts),
        std::move(focus_keys)));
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
    if (query_cache_) {
        if (changed_panel == PanelKind::kSessions) {
            state_.replace_windows({});
            state_.replace_panes({});
        }
        if (changed_panel == PanelKind::kWindows) {
            state_.replace_panes({});
        }
    }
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
    if ((restore_worker_ || save_worker_) &&
        (std::holds_alternative<actions::Quit>(action) ||
         std::holds_alternative<actions::AttachSession>(action) ||
         std::holds_alternative<actions::SwitchSession>(action))) {
        after_operation_ = action;
        return dispatch_app_action(actions::CancelOperation{}, now_ms);
    }
    if ((restore_worker_ || save_worker_) &&
        std::holds_alternative<actions::DeleteSnapshot>(action)) {
        return fail_app_action("Cancel the snapshot operation with Esc before deleting a snapshot",
                               now_ms);
    }
    return std::visit(
        [&](const auto& concrete) -> Result<void> {
            using T = std::decay_t<decltype(concrete)>;
            if constexpr (std::is_same_v<T, actions::Quit>) {
                quit_requested_ = true;
                return {};
            } else if constexpr (std::is_same_v<T, actions::CancelOperation>) {
                if (restore_worker_) {
                    restore_worker_->request_stop();
                }
                if (save_worker_) {
                    save_worker_->request_stop();
                }
                if (restore_worker_ || save_worker_) {
                    push_notification(ui::NotificationRequest{
                        .text = "Cancelling snapshot operation; waiting for child cleanup",
                        .severity = ui::NotificationSeverity::kWarning,
                        .created_ms = now_ms,
                        .ttl_ms = 6000,
                        .tag = "snapshot",
                    });
                }
                return {};
            } else if constexpr (std::is_same_v<T, actions::SaveSnapshot>) {
                if (restore_worker_ || save_worker_) {
                    return fail_app_action("A snapshot operation is already running", now_ms);
                }
                auto save = dependencies_.snapshot_saver;
                if (!save) {
                    save = [runner = dependencies_.tmux_runner,
                            config = dependencies_.run_config](std::stop_token stop) mutable {
                        config.command_options.stop_token = stop;
                        return snapshots::save_snapshot(runner, config);
                    };
                }
                save_worker_ = std::make_unique<io::Task>(std::move(save));
                push_notification(ui::NotificationRequest{
                    .text = "Saving snapshot... Esc cancels",
                    .severity = ui::NotificationSeverity::kInfo,
                    .created_ms = now_ms,
                    .ttl_ms = 120000,
                    .tag = "snapshot",
                });
                return {};
            } else if constexpr (std::is_same_v<T, actions::OpenManagementInput>) {
                return open_management_input(concrete.operation, now_ms);
            } else if constexpr (std::is_same_v<T, actions::Refresh>) {
                if (query_cache_) {
                    query_cache_->invalidate();
                }
                next_snapshot_refresh_ = {};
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
            } else if constexpr (std::is_same_v<T, actions::OpenCommandPrompt>) {
                history_position_ = command_history_.size();
                history_draft_.clear();
                completions_.clear();
                open_input(InputKind::kCommand, "Command", "Tab completes; Up/Down recall history");
                return {};
            } else if constexpr (std::is_same_v<T, actions::OpenProjectPicker>) {
                project_template_.reset();
                open_project_picker();
                return {};
            } else if constexpr (std::is_same_v<T, actions::OpenGlobalSearch>) {
                open_global_search();
                return {};
            } else if constexpr (std::is_same_v<T, actions::OpenLayoutPicker>) {
                return open_layout_picker(concrete.operation, now_ms);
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
    if (result) {
        if (const auto* created = std::get_if<actions::NewSession>(&action)) {
            pending_session_selection_ = created->session;
        } else if (const auto* renamed = std::get_if<actions::RenameSession>(&action)) {
            pending_session_selection_ = renamed->new_name;
        } else if (const auto* materialized = std::get_if<actions::MaterializeTemplate>(&action)) {
            pending_session_selection_ = materialized->session;
        }
    }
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
    if (restore_worker_ || save_worker_) {
        return std::unexpected(
            Error{ErrorKind::kInvalidInput, "a snapshot operation is already running"});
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
        next_snapshot_refresh_ = {};
        if (query_cache_) {
            query_cache_->invalidate();
        }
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
        if (query_cache_) {
            query_cache_->invalidate();
        }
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
    std::vector<ui::popups::Choice<std::string>> choices;
    for (const auto& [name, tmpl] : dependencies_.templates.map) {
        const std::string value{name.as_str()};
        choices.push_back({value, value, value, std::to_string(tmpl.windows.size()) + " windows"});
    }
    open_picker("Materialize Template",
                std::move(choices),
                [this](std::string value, std::int64_t) -> Result<void> {
                    project_template_ = tmux::TemplateName::from_validated(std::move(value));
                    open_directory_picker();
                    return {};
                });
}

void App::open_picker(std::string title,
                      std::vector<ui::popups::Choice<std::string>> choices,
                      std::function<Result<void>(std::string, std::int64_t)> submit) {
    global_search_open_ = false;
    layout_picker_.reset();
    picker_submit_ = std::move(submit);
    picker_popup_ = std::make_unique<ui::popups::ListPickerPopup<std::string>>(
        ui::popups::ListPickerPopupConfig<std::string>{
            .popup = {.id = "picker",
                      .title = std::move(title),
                      .cancel_enabled = true,
                      .cancel_action = std::nullopt,
                      .sizing = {.width = 72, .height = 18},
                      .theme = state_.theme},
            .choices = std::move(choices),
            .filter_mode = ui::popups::FilterMode::kFuzzy,
            .empty_text = "No choices available",
            .submit = [](const std::string&) -> ui::Action {
                return ui::ClosePopup{.id = "picker"};
            },
        });
}

bool App::handle_picker_key(const ui::Key& key, std::int64_t now_ms) {
    const auto selected = picker_popup_->selected_value();
    const auto result = picker_popup_->handle_key(key);
    if (result.should_close || picker_popup_->closed()) {
        auto submit = std::move(picker_submit_);
        picker_popup_.reset();
        global_search_open_ = false;
        layout_picker_.reset();
        if (key == ui::Key::named(ui::KeyCode::kEnter) && selected && submit) {
            auto submitted = submit(*selected, now_ms);
            if (!submitted) {
                (void)fail_app_action(std::string{submitted.error().message()}, now_ms);
            }
        }
    }
    if (global_search_open_) {
        update_search_preview();
    }
    return true;
}

void App::refresh_workspace() {
    auto windows = tmux::list_windows_all(query_runner_, dependencies_.run_config);
    auto panes = tmux::list_panes_all(query_runner_, dependencies_.run_config);
    if (windows) {
        all_windows_ = std::move(*windows);
    }
    if (panes) {
        all_panes_ = std::move(*panes);
    }
}

std::vector<ui::popups::Choice<std::string>> App::workspace_choices() const {
    using actions::LayoutOperation;
    std::vector<ui::popups::Choice<std::string>> choices;
    if (layout_picker_ == LayoutOperation::kRotate) {
        return {{"up", "up", "Rotate up", ""}, {"down", "down", "Rotate down", ""}};
    }
    if (layout_picker_ == LayoutOperation::kSelectLayout) {
        for (const auto* name :
             {"even-horizontal", "even-vertical", "main-horizontal", "main-vertical", "tiled"}) {
            choices.push_back({name, name, name, ""});
        }
        return choices;
    }
    if (global_search_open_ || layout_picker_ == LayoutOperation::kMoveWindow) {
        for (const auto& session : state_.sessions()) {
            const std::string name{session.name.as_str()};
            const std::string id = "s:" + name;
            choices.push_back({id, id, name, "session"});
        }
    }
    if (global_search_open_ || layout_picker_ == LayoutOperation::kJoinPane) {
        for (const auto& window : all_windows_) {
            if (!global_search_open_ && layout_window_ == window.id) {
                continue;
            }
            const std::string id = "w:" + std::string{window.id.as_str()};
            choices.push_back({id,
                               id,
                               std::string{window.session.as_str()} + ":" + window.name,
                               "window " + std::string{window.id.as_str()}});
        }
    }
    if (global_search_open_ || layout_picker_ == LayoutOperation::kSwapPane) {
        for (const auto& pane : all_panes_) {
            if (!global_search_open_ && layout_pane_ == pane.id) {
                continue;
            }
            const auto window = std::ranges::find(all_windows_, pane.window_id, &tmux::Window::id);
            if (window == all_windows_.end()) {
                continue;
            }
            const std::string id = "p:" + std::string{pane.id.as_str()};
            choices.push_back({id,
                               id,
                               std::string{window->session.as_str()} + ":" + window->name + "/" +
                                   std::string{pane.id.as_str()},
                               pane.command + "  " + pane.current_path});
        }
    }
    return choices;
}

void App::open_global_search() {
    refresh_workspace();
    open_picker("Search All", {}, [this](std::string value, std::int64_t now_ms) {
        return jump_to(std::move(value), now_ms);
    });
    global_search_open_ = true;
    picker_popup_->replace_choices(workspace_choices());
    preview_pane_.reset();
    update_search_preview();
}

void App::update_search_preview() {
    auto selected = picker_popup_->selected_value();
    std::optional<tmux::WindowId> window;
    std::optional<tmux::PaneId> pane;
    if (selected && selected->starts_with("p:")) {
        auto parsed = tmux::PaneId::make(selected->substr(2));
        if (parsed) {
            pane = *parsed;
        }
    } else if (selected && selected->starts_with("w:")) {
        auto parsed = tmux::WindowId::make(selected->substr(2));
        if (parsed) {
            window = *parsed;
        }
    } else if (selected) {
        for (const auto& item : all_windows_) {
            if (item.session.as_str() == selected->substr(2)) {
                if (!window || item.active) {
                    window = item.id;
                }
                if (item.active) {
                    break;
                }
            }
        }
    }
    if (window) {
        for (const auto& item : all_panes_) {
            if (item.window_id == *window) {
                if (!pane || item.active) {
                    pane = item.id;
                }
                if (item.active) {
                    break;
                }
            }
        }
    }
    if (pane != preview_pane_) {
        search_preview_ = "Loading preview...";
        preview_pane_ = pane;
    }
    if (!pane) {
        search_preview_ = "No matching pane";
        return;
    }
    if (pane == dependencies_.current_pane) {
        search_preview_ = "Current lazytmux pane";
        return;
    }
    auto capture = tmux::capture_pane(*pane, query_runner_, dependencies_.run_config);
    if (capture) {
        search_preview_ = std::move(*capture);
    } else if (capture.error().kind() != ErrorKind::kPending) {
        search_preview_ = std::string{capture.error().message()};
    }
}

Result<void> App::jump_to(std::string value, std::int64_t now_ms) {
    std::optional<tmux::SessionName> session;
    std::optional<tmux::SwitchTarget> target;
    if (value.starts_with("s:")) {
        auto name = tmux::SessionName::make(value.substr(2));
        if (name) {
            session = *name;
            target = *name;
        }
    } else {
        std::optional<tmux::WindowId> window;
        if (value.starts_with("w:")) {
            auto id = tmux::WindowId::make(value.substr(2));
            if (id) {
                window = *id;
                target = *id;
            }
        } else if (value.starts_with("p:")) {
            auto id = tmux::PaneId::make(value.substr(2));
            if (id) {
                target = *id;
                const auto it = std::ranges::find(all_panes_, *id, &tmux::Pane::id);
                if (it != all_panes_.end()) {
                    window = it->window_id;
                }
            }
        }
        if (window) {
            const auto it = std::ranges::find(all_windows_, *window, &tmux::Window::id);
            if (it != all_windows_.end()) {
                session = it->session;
            }
        }
    }
    if (!session || !target) {
        return fail_app_action("Search target disappeared; refresh and try again", now_ms);
    }
    (void)state_.select_session(*session);
    if (dependencies_.inside_tmux) {
        return handle_action(actions::SwitchSession{*target}, now_ms);
    }
    return handle_action(actions::AttachSession{*session, *target}, now_ms);
}

Result<void> App::open_layout_picker(actions::LayoutOperation operation, std::int64_t now_ms) {
    using actions::LayoutOperation;
    layout_window_ = state_.selected_window();
    layout_pane_ = state_.selected_pane();
    if (!layout_window_ ||
        ((operation == LayoutOperation::kJoinPane || operation == LayoutOperation::kSwapPane) &&
         !layout_pane_)) {
        return fail_app_action("Select a window or pane first", now_ms);
    }
    refresh_workspace();
    const auto window = *layout_window_;
    const auto pane = layout_pane_;
    std::string title;
    switch (operation) {
        case LayoutOperation::kMoveWindow:
            title = "Move Window to Session";
            break;
        case LayoutOperation::kJoinPane:
            title = "Join Pane into Window";
            break;
        case LayoutOperation::kSwapPane:
            title = "Swap Pane With";
            break;
        case LayoutOperation::kRotate:
            title = "Rotate Panes";
            break;
        case LayoutOperation::kSelectLayout:
            title = "Choose Layout";
            break;
    }
    open_picker(
        std::move(title),
        {},
        [this, operation, window, pane](std::string value,
                                        std::int64_t submitted_ms) -> Result<void> {
            switch (operation) {
                case LayoutOperation::kMoveWindow: {
                    auto session = tmux::SessionName::make(value.substr(2));
                    if (session) {
                        return handle_action(actions::MoveWindow{window, *session}, submitted_ms);
                    }
                    break;
                }
                case LayoutOperation::kJoinPane: {
                    auto destination = tmux::WindowId::make(value.substr(2));
                    if (destination) {
                        return handle_action(actions::JoinPane{*pane, *destination}, submitted_ms);
                    }
                    break;
                }
                case LayoutOperation::kSwapPane: {
                    auto destination = tmux::PaneId::make(value.substr(2));
                    if (destination) {
                        return handle_action(actions::SwapPanes{*pane, *destination}, submitted_ms);
                    }
                    break;
                }
                case LayoutOperation::kRotate:
                    return handle_action(
                        actions::RotatePanes{window,
                                             value == "up" ? tmux::RotateDirection::kUp
                                                           : tmux::RotateDirection::kDown},
                        submitted_ms);
                case LayoutOperation::kSelectLayout: {
                    const std::array<std::string_view, 5> names{"even-horizontal",
                                                                "even-vertical",
                                                                "main-horizontal",
                                                                "main-vertical",
                                                                "tiled"};
                    const auto it = std::ranges::find(names, value);
                    if (it != names.end()) {
                        return handle_action(
                            actions::SelectLayout{
                                window,
                                static_cast<tmux::Layout>(std::distance(names.begin(), it))},
                            submitted_ms);
                    }
                    break;
                }
            }
            return fail_app_action("Invalid layout destination", submitted_ms);
        });
    layout_picker_ = operation;
    picker_popup_->replace_choices(workspace_choices());
    return {};
}

void App::open_project_picker() {
    std::vector<ui::popups::Choice<std::string>> choices;
    for (const auto& session : state_.sessions()) {
        const std::string name{session.name.as_str()};
        choices.push_back({"session:" + name, "session:" + name, name, "existing session"});
    }
    choices.push_back({"new", "new", "New project session", "choose a directory"});
    open_picker("Projects and Sessions",
                std::move(choices),
                [this](std::string value, std::int64_t now_ms) -> Result<void> {
                    if (value == "new") {
                        open_directory_picker();
                        return {};
                    }
                    auto session = tmux::SessionName::make(value.substr(8));
                    if (!session) {
                        return std::unexpected(std::move(session).error());
                    }
                    if (dependencies_.inside_tmux) {
                        return handle_action(actions::SwitchSession{*session}, now_ms);
                    }
                    return handle_action(actions::AttachSession{*session}, now_ms);
                });
}

void App::open_directory_picker() {
    const auto cwd = selected_pane_path().string();
    std::vector<ui::popups::Choice<std::string>> choices{
        {"cwd", cwd, cwd, "current directory"},
        {"manual", "", "Enter a directory manually", "works without zoxide"},
    };
    if (directories_ready_) {
        for (const auto& entry : directories_) {
            const auto path = entry.path.string();
            std::error_code ec;
            if (path != cwd && std::filesystem::is_directory(entry.path, ec)) {
                choices.push_back({path, path, path, "zoxide"});
            }
        }
    }
    open_picker("Working Directory",
                std::move(choices),
                [this](std::string value, std::int64_t) -> Result<void> {
                    if (value.empty()) {
                        open_input(InputKind::kProjectPath,
                                   "Working Directory",
                                   "Enter directory path",
                                   selected_pane_path().string());
                    } else {
                        open_project_name(std::move(value));
                    }
                    return {};
                });
}

void App::open_project_name(std::string path) {
    project_path_ = std::move(path);
    auto initial = project_template_ ? std::string{project_template_->as_str()}
                                     : project_path_.filename().string();
    for (auto& ch : initial) {
        if (ch == '.' || ch == ':') {
            ch = '-';
        }
    }
    open_input(InputKind::kProjectName,
               project_template_ ? "Materialize Template" : "New Project Session",
               "Session name",
               initial.empty() ? "project" : initial);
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
    input_session_ =
        pending_session_selection_ ? pending_session_selection_ : state_.selected_session();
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
    if (*input_kind_ == InputKind::kCommand) {
        if (key == ui::Key::named(ui::KeyCode::kArrowUp) ||
            key == ui::Key::named(ui::KeyCode::kArrowDown)) {
            if (history_position_ == command_history_.size()) {
                history_draft_ = input_popup_->value();
            }
            if (key == ui::Key::named(ui::KeyCode::kArrowUp) && history_position_ > 0) {
                --history_position_;
            } else if (key == ui::Key::named(ui::KeyCode::kArrowDown) &&
                       history_position_ < command_history_.size()) {
                ++history_position_;
            }
            input_popup_->set_value(history_position_ == command_history_.size()
                                        ? history_draft_
                                        : command_history_[history_position_]);
            completions_.clear();
            return true;
        }
        if (key == ui::Key::named(ui::KeyCode::kTab)) {
            if (completions_.empty() || input_popup_->value() != completion_value_) {
                completions_ =
                    cmdmode::complete(input_popup_->value(),
                                      cmdmode::action_commands(),
                                      [this](cmdmode::ArgKind kind) {
                                          std::vector<std::string> values;
                                          if (kind == cmdmode::ArgKind::Session) {
                                              for (const auto& session : state_.sessions()) {
                                                  values.emplace_back(session.name.as_str());
                                              }
                                          } else if (kind == cmdmode::ArgKind::Window) {
                                              for (const auto& window : state_.windows()) {
                                                  values.emplace_back(window.id.as_str());
                                              }
                                          } else if (kind == cmdmode::ArgKind::Pane) {
                                              for (const auto& pane : state_.panes()) {
                                                  values.emplace_back(pane.id.as_str());
                                              }
                                          }
                                          return values;
                                      });
                completion_position_ = 0;
            }
            if (!completions_.empty()) {
                completion_value_ = completions_[completion_position_++ % completions_.size()];
                input_popup_->set_value(completion_value_);
            }
            return true;
        }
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
        case InputKind::kProjectPath:
            open_project_name(std::move(value));
            return {};
        case InputKind::kProjectName: {
            std::error_code ec;
            if (!std::filesystem::is_directory(project_path_, ec)) {
                open_input(InputKind::kProjectPath,
                           "Working Directory",
                           "Enter an existing directory",
                           project_path_.string());
                return fail_app_action("Working directory does not exist", now_ms);
            }
            auto name = tmux::SessionName::make(value);
            if (!name) {
                open_input(
                    InputKind::kProjectName, "Session Name", "Enter a valid session name", value);
                return fail_app_action(std::string{name.error().message()}, now_ms);
            }
            if (project_template_) {
                return handle_action(
                    actions::MaterializeTemplate{*name, *project_template_, project_path_}, now_ms);
            }
            return handle_action(actions::NewSession{*name, project_path_, true}, now_ms);
        }
        case InputKind::kCommand: {
            auto action = cmdmode::parse_action(value, state_);
            if (!action) {
                open_input(
                    InputKind::kCommand, "Command", "Tab completes; Up/Down recall history", value);
                return fail_app_action(std::string{action.error().message()}, now_ms);
            }
            if (command_history_.empty() || command_history_.back() != value) {
                command_history_.push_back(std::move(value));
                if (command_history_.size() > 100) {
                    command_history_.erase(command_history_.begin());
                }
            }
            return handle_action(*action, now_ms);
        }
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
