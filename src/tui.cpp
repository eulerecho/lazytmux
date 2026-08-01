#include <lazytmux/config.hpp>
#include <lazytmux/frecency_rank.hpp>
#include <lazytmux/frecency_store.hpp>
#include <lazytmux/proc.hpp>
#include <lazytmux/snapshots/ops.hpp>
#include <lazytmux/snapshots/restore.hpp>
#include <lazytmux/templates.hpp>
#include <lazytmux/tmux/commands.hpp>
#include <lazytmux/tmux/socket.hpp>
#include <lazytmux/tui.hpp>
#include <lazytmux/ui/ftxui_key.hpp>

#include <chrono>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <format>
#include <ftxui/component/component.hpp>
#include <ftxui/component/loop.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/screen/terminal.hpp>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <unistd.h>
#include <utility>

namespace lazytmux::tui {
namespace {

class BracketedPaste {
public:
    BracketedPaste() {
        std::cout << "\x1b[?2004h" << std::flush;
    }
    ~BracketedPaste() {
        std::cout << "\x1b[?2004l" << std::flush;
    }
    BracketedPaste(const BracketedPaste&) = delete;
    BracketedPaste& operator=(const BracketedPaste&) = delete;
};

std::int64_t now_ms() {
    using Clock = std::chrono::steady_clock;
    using Milliseconds = std::chrono::milliseconds;
    return std::chrono::duration_cast<Milliseconds>(Clock::now().time_since_epoch()).count();
}

std::int64_t now_unix_seconds() {
    using Clock = std::chrono::system_clock;
    using Seconds = std::chrono::seconds;
    return std::chrono::duration_cast<Seconds>(Clock::now().time_since_epoch()).count();
}

Result<std::filesystem::path> default_frecency_store_path() {
    if (const char* state = std::getenv("XDG_STATE_HOME");
        state != nullptr && !std::string_view{state}.empty()) {
        return std::filesystem::path{state} / "lazytmux" / "frecency.json";
    }
    if (const char* home = std::getenv("HOME");
        home != nullptr && !std::string_view{home}.empty()) {
        return std::filesystem::path{home} / ".local" / "state" / "lazytmux" / "frecency.json";
    }
    return std::unexpected(
        Error{ErrorKind::kNotFound, "HOME or XDG_STATE_HOME is required for frecency store"});
}

bool is_inside_tmux() {
    if (const char* tmux = std::getenv("TMUX"); tmux != nullptr) {
        return tmux::parse_tmux_socket(tmux).has_value();
    }
    return false;
}

bool targets_current_server(const tmux::SocketSelection& socket) {
    const char* raw = std::getenv("TMUX");
    if (raw == nullptr) {
        return false;
    }
    const auto current = tmux::parse_tmux_socket(raw);
    if (!current.has_value()) {
        return false;
    }
    if (socket.kind == tmux::SocketSelectionKind::kDefault) {
        return true;
    }
    std::filesystem::path target = socket.value;
    if (socket.kind == tmux::SocketSelectionKind::kNamed) {
        const char* temp = std::getenv("TMUX_TMPDIR");
        target = std::filesystem::path{temp != nullptr ? temp : "/tmp"} /
                 ("tmux-" + std::to_string(::getuid())) / socket.value;
    }
    std::error_code ec;
    const auto canonical_target = std::filesystem::weakly_canonical(target, ec);
    if (ec) {
        return false;
    }
    const auto canonical_current = std::filesystem::weakly_canonical(*current, ec);
    return !ec && canonical_target == canonical_current;
}

std::optional<tmux::PaneId> current_pane_from_environment(const tmux::SocketSelection& socket) {
    if (!targets_current_server(socket)) {
        return std::nullopt;
    }
    if (const char* pane = std::getenv("TMUX_PANE"); pane != nullptr) {
        auto parsed = tmux::PaneId::make(pane);
        if (parsed.has_value()) {
            return *parsed;
        }
    }
    return std::nullopt;
}

Result<void> run_interactive_loop(App& app) {
    auto screen = ftxui::ScreenInteractive::Fullscreen();
    ui::InputDecoder input_decoder;
    auto component = ftxui::Renderer([&] {
        const auto size = ftxui::Terminal::Size();
        app.tick(now_ms());
        return app.render(size.dimx, size.dimy);
    });
    component = ftxui::CatchEvent(component, [&](const ftxui::Event& event) {
        if (event == ftxui::Event::Custom) {
            return true;
        }
        const auto key = input_decoder.decode(event);
        if (!key.has_value()) {
            return false;
        }

        const bool handled = app.handle_key(*key, now_ms());
        if (app.quit_requested()) {
            screen.ExitLoopClosure()();
        }
        return handled;
    });

    ftxui::Loop loop{&screen, component};
    const BracketedPaste paste_mode;
    while (!loop.HasQuitted()) {
        screen.PostEvent(ftxui::Event::Custom);
        loop.RunOnce();
        if (app.quit_requested()) {
            screen.ExitLoopClosure()();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{50});
    }
    return {};
}

actions::ActionHandler::TemplateMaterializer make_template_materializer(
    tmux::CommandRunner runner, tmux::RunConfig run_config) {
    return [runner = std::move(runner), run_config = std::move(run_config)](
               const actions::MaterializeTemplate& action) -> Result<void> {
        auto loaded = config::load_config();
        if (loaded.used_defaults_due_to_error) {
            return std::unexpected(Error{
                ErrorKind::kConfig,
                loaded.warning.value_or(
                    "config could not be loaded; refusing to materialize template"),
            });
        }

        const auto& templates = loaded.config.templates.map;
        const auto it = templates.find(action.template_name);
        if (it == templates.end()) {
            return std::unexpected(Error{
                ErrorKind::kNotFound,
                std::format("template not found: {}", action.template_name.as_str()),
            });
        }

        return templates::materialize_template(
            action.session, it->second, action.path, runner, run_config);
    };
}

Result<void> replace_process(const exec::ReplaceProcess& replace,
                             std::span<const std::string> argv) {
    if (!replace) {
        return std::unexpected(
            Error{ErrorKind::kInternal, "TUI exec replacement is not configured"});
    }
    return replace(argv);
}

}  // namespace

Dependencies default_dependencies(const tmux::SocketSelection& socket) {
    auto runner = tmux::default_command_runner();
    tmux::RunConfig run_config;
    run_config.socket = socket;

    auto dependencies = Dependencies{
        .app = AppDependencies{
            .tmux_runner = runner,
            .run_config = run_config,
            .snapshot_lister = [runner, run_config]() -> Result<std::vector<snapshots::Snapshot>> {
                auto dir = snapshots::server_resurrect_dir(runner, run_config);
                if (!dir) {
                    return std::unexpected(std::move(dir).error());
                }
                return *dir ? snapshots::list_snapshots_in(**dir)
                            : Result<std::vector<snapshots::Snapshot>>{
                                  std::vector<snapshots::Snapshot>{}};
            },
            .template_materializer = make_template_materializer(runner, run_config),
            .snapshot_restorer = {},
            .snapshot_deleter =
                [](const actions::DeleteSnapshot& action) {
                    return snapshots::delete_snapshot(action.path);
                },
            .session_visit_recorder = [](const tmux::SessionName& session) -> Result<void> {
                auto path = default_frecency_store_path();
                if (!path.has_value()) {
                    return std::unexpected(std::move(path).error());
                }
                return frecency::record_session_visit(*path, session, now_unix_seconds());
            },
            .inside_tmux = targets_current_server(socket),
            .current_pane = current_pane_from_environment(socket),
            .tmux_ancestor_count = nesting::count_tmux_in_walk(
                static_cast<std::uint32_t>(::getpid()), proc::make_proc_walker()),
        },
        .replace_process = [clear_host = is_inside_tmux() && !targets_current_server(socket)](
                               std::span<const std::string> argv) -> Result<void> {
            if (clear_host) {
                std::vector<std::string> clean_argv{
                    "/usr/bin/env", "-u", "TMUX", "-u", "TMUX_PANE"};
                clean_argv.insert(clean_argv.end(), argv.begin(), argv.end());
                return exec::replace_process(clean_argv);
            }
            return exec::replace_process(argv);
        },
        .loop = run_interactive_loop,
    };
    auto loaded = config::load_config();
    dependencies.app.theme = loaded.config.theme;
    dependencies.app.templates = loaded.config.templates;
    dependencies.app.keys = loaded.config.keys;
    dependencies.app.live_updates = true;
    dependencies.app.snapshot_loader =
        [runner,
         run_config](std::stop_token stop) mutable -> Result<std::vector<snapshots::Snapshot>> {
        auto config = run_config;
        config.command_options.stop_token = stop;
        auto dir = snapshots::server_resurrect_dir(runner, config);
        if (!dir) {
            return std::unexpected(std::move(dir).error());
        }
        return *dir ? snapshots::list_snapshots_in(**dir)
                    : Result<std::vector<snapshots::Snapshot>>{std::vector<snapshots::Snapshot>{}};
    };
    dependencies.app.directory_loader = [](std::stop_token stop) {
        return zoxide::load_top(100, "zoxide", stop);
    };
    if (loaded.warning.has_value()) {
        dependencies.app.startup_warnings.push_back(*loaded.warning);
    }
    const auto store_path = default_frecency_store_path();
    if (store_path.has_value()) {
        auto index = frecency::load_index(*store_path);
        if (index.has_value()) {
            dependencies.app.frecency_index = std::move(*index);
            dependencies.app.frecency_now = now_unix_seconds();
        } else {
            dependencies.app.startup_warnings.push_back("Frecency load failed: " +
                                                        std::string{index.error().message()});
        }
    } else {
        dependencies.app.startup_warnings.push_back(std::string{store_path.error().message()});
    }
    return dependencies;
}

Result<int> run(const tmux::SocketSelection& socket) {
    return run(default_dependencies(socket));
}

Result<int> run(Dependencies dependencies) {
    App app{std::move(dependencies.app)};
    auto refreshed = app.refresh_all();
    if (!refreshed.has_value() && refreshed.error().kind() != ErrorKind::kExternalCommandFailure &&
        refreshed.error().kind() != ErrorKind::kTimeout) {
        return std::unexpected(std::move(refreshed).error());
    }

    if (!dependencies.loop) {
        return std::unexpected(Error{ErrorKind::kInternal, "TUI loop is not configured"});
    }
    auto loop_result = dependencies.loop(app);
    if (!loop_result.has_value()) {
        return std::unexpected(std::move(loop_result).error());
    }

    if (app.exit_request().has_value()) {
        auto replaced = replace_process(dependencies.replace_process, app.exit_request()->argv);
        if (!replaced.has_value()) {
            return std::unexpected(std::move(replaced).error());
        }
    }
    return 0;
}

}  // namespace lazytmux::tui
