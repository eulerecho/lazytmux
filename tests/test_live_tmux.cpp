#include <lazytmux/config.hpp>
#include <lazytmux/io/process.hpp>
#include <lazytmux/templates.hpp>
#include <lazytmux/tmux/commands.hpp>
#include <lazytmux/tmux/ids.hpp>
#include <lazytmux/tmux/run.hpp>
#include <lazytmux/tmux/types.hpp>
#include <lazytmux/tui.hpp>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <ftxui/screen/screen.hpp>
#include <gtest/gtest.h>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

#ifndef LAZYTMUX_BINARY_PATH
#error "LAZYTMUX_BINARY_PATH must point at the built lazytmux binary"
#endif

namespace lazytmux {
namespace {

using namespace std::chrono_literals;

constexpr int kPollAttempts = 150;
constexpr auto kPollDelay = 20ms;

std::string lazytmux_binary() {
    const char* installed = std::getenv("LAZYTMUX_TEST_BINARY");
    return installed != nullptr && *installed != '\0' ? installed : LAZYTMUX_BINARY_PATH;
}

bool tmux_available() {
    auto version = io::run_command(std::vector<std::string>{"tmux", "-V"});
    return version && version->exit_code == 0;
}

class ScopedEnv {
public:
    ScopedEnv(std::string name, std::string value) : name_(std::move(name)) {
        if (const char* current = std::getenv(name_.c_str()); current != nullptr) {
            previous_ = current;
        }
        EXPECT_EQ(::setenv(name_.c_str(), value.c_str(), 1), 0) << std::strerror(errno);
    }

    ScopedEnv(const ScopedEnv&) = delete;
    ScopedEnv& operator=(const ScopedEnv&) = delete;

    ~ScopedEnv() {
        if (previous_) {
            static_cast<void>(::setenv(name_.c_str(), previous_->c_str(), 1));
        } else {
            static_cast<void>(::unsetenv(name_.c_str()));
        }
    }

private:
    std::string name_;
    std::optional<std::string> previous_;
};

class LiveTmuxServer {
public:
    explicit LiveTmuxServer(std::string_view test_name) {
        name_prefix_ = "ltlive_" + std::to_string(::getpid()) + "_" + std::string{test_name};
        root_ = std::filesystem::temp_directory_path() /
                ("lazytmux-live-" + std::to_string(::getpid()) + "-" + std::string{test_name});
        socket_path_ = root_ / "tmux.sock";
        std::filesystem::remove_all(root_);
        std::filesystem::create_directories(root_);

        config_.socket = tmux::SocketSelection::path(socket_path_.string());
        config_.command_options.timeout = 5s;
    }

    LiveTmuxServer(const LiveTmuxServer&) = delete;
    LiveTmuxServer& operator=(const LiveTmuxServer&) = delete;

    ~LiveTmuxServer() {
        const std::vector<std::string> args{"kill-server"};
        auto ignored = tmux::run_status(args, config_);
        (void)ignored;
        if (::testing::Test::HasFailure()) {
            std::cerr << "Preserved failed live-test files: " << root_ << '\n';
            return;
        }
        std::filesystem::remove_all(root_);
    }

    [[nodiscard]] const tmux::RunConfig& config() const noexcept {
        return config_;
    }

    [[nodiscard]] const std::filesystem::path& root() const noexcept {
        return root_;
    }

    [[nodiscard]] Result<void> start() const {
        const auto bootstrap = session("bootstrap");
        const auto socket = socket_path_.string();
        const auto cwd = root_.string();
        const auto name = std::string{bootstrap.as_str()};

        const pid_t child = ::fork();
        if (child == -1) {
            return std::unexpected(Error{
                ErrorKind::kIo,
                std::string{"failed to fork tmux bootstrap: "} + std::strerror(errno),
            });
        }

        if (child == 0) {
            const int devnull = ::open("/dev/null", O_RDWR);
            if (devnull >= 0) {
                ::dup2(devnull, STDIN_FILENO);
                ::dup2(devnull, STDOUT_FILENO);
                ::dup2(devnull, STDERR_FILENO);
                if (devnull > STDERR_FILENO) {
                    ::close(devnull);
                }
            }
            ::execlp("tmux",
                     "tmux",
                     "-S",
                     socket.c_str(),
                     "-f",
                     "/dev/null",
                     "new-session",
                     "-d",
                     "-s",
                     name.c_str(),
                     "-c",
                     cwd.c_str(),
                     static_cast<char*>(nullptr));
            ::_exit(127);
        }

        int status = 0;
        pid_t waited = 0;
        do {
            waited = ::waitpid(child, &status, 0);
        } while (waited == -1 && errno == EINTR);

        if (waited == -1) {
            return std::unexpected(Error{
                ErrorKind::kIo,
                std::string{"failed to wait for tmux bootstrap: "} + std::strerror(errno),
            });
        }
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            return std::unexpected(Error{
                ErrorKind::kExternalCommandFailure,
                "tmux bootstrap failed",
            });
        }
        return {};
    }

    [[nodiscard]] tmux::SessionName session(std::string_view suffix) const {
        auto name = tmux::SessionName::make(name_prefix_ + "_" + std::string{suffix});
        EXPECT_TRUE(name.has_value()) << name.error().display();
        return std::move(name).value();
    }

private:
    std::string name_prefix_;
    std::filesystem::path root_;
    std::filesystem::path socket_path_;
    tmux::RunConfig config_;
};

bool has_session(const std::vector<tmux::Session>& sessions, const tmux::SessionName& name) {
    return std::ranges::any_of(sessions,
                               [&](const tmux::Session& session) { return session.name == name; });
}

std::optional<tmux::Window> find_window(const std::vector<tmux::Window>& windows,
                                        std::string_view name) {
    const auto it = std::ranges::find_if(
        windows, [&](const tmux::Window& window) { return window.name == name; });
    if (it == windows.end()) {
        return std::nullopt;
    }
    return *it;
}

bool capture_eventually_contains(const tmux::PaneId& pane,
                                 const tmux::RunConfig& config,
                                 std::string_view needle) {
    for (int i = 0; i < kPollAttempts; ++i) {
        auto captured = tmux::capture_pane(pane, config);
        if (captured && captured->find(needle) != std::string::npos) {
            return true;
        }
        std::this_thread::sleep_for(kPollDelay);
    }
    if (auto captured = tmux::capture_pane(pane, config); captured) {
        std::cerr << "Expected pane text: " << needle << "\nActual pane:\n" << *captured << '\n';
    }
    return false;
}

bool file_eventually_contains(const std::filesystem::path& path, std::string_view needle) {
    for (int i = 0; i < kPollAttempts; ++i) {
        std::ifstream in(path);
        if (in) {
            const std::string text{std::istreambuf_iterator<char>{in},
                                   std::istreambuf_iterator<char>{}};
            if (text.find(needle) != std::string::npos) {
                return true;
            }
        }
        std::this_thread::sleep_for(kPollDelay);
    }
    return false;
}

void write_file(const std::filesystem::path& path, std::string_view contents) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path);
    ASSERT_TRUE(out) << "failed to open " << path;
    out << contents;
    out.close();
    ASSERT_TRUE(out) << "failed to write " << path;
}

std::vector<std::string> lazytmux_argv(const LiveTmuxServer& server,
                                       std::vector<std::string> args) {
    std::vector<std::string> argv{
        lazytmux_binary(),
        "-S",
        server.config().socket.value,
    };
    argv.insert(argv.end(), args.begin(), args.end());
    return argv;
}

Result<io::CommandResult> run_lazytmux(const LiveTmuxServer& server,
                                       std::vector<std::string> args,
                                       const io::CommandOptions& options = {}) {
    return io::run_command(lazytmux_argv(server, std::move(args)), options);
}

TEST(LiveTmuxTest, CliBinaryPrintsVersion) {
    auto version = io::run_command(std::vector<std::string>{lazytmux_binary(), "--version"});
    ASSERT_TRUE(version.has_value()) << version.error().display();
    EXPECT_EQ(version->exit_code, 0) << version->stderr_text;
    EXPECT_NE(version->stdout_text.find("lazytmux "), std::string::npos);
}

std::string render_app(const App& app, int width = 100, int height = 30) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, app.render(width, height));
    return screen.ToString();
}

TEST(LiveTmuxTest, StartsScratchServerAndListsSessions) {
    if (!tmux_available()) {
        GTEST_SKIP() << "tmux executable is not available";
    }
    LiveTmuxServer server{"list"};
    auto started = server.start();
    ASSERT_TRUE(started.has_value()) << started.error().display();
    const auto session = server.session("list");

    auto created = tmux::new_session(session, server.root(), true, server.config());
    ASSERT_TRUE(created.has_value()) << created.error().display();

    auto sessions = tmux::list_sessions(server.config());
    ASSERT_TRUE(sessions.has_value()) << sessions.error().display();
    EXPECT_TRUE(has_session(*sessions, session));

    auto info = tmux::server_info(server.config());
    ASSERT_TRUE(info.has_value()) << info.error().display();
    EXPECT_GE(info->session_count, 1U);
}

TEST(LiveTmuxTest, RenamesSessionAndChecksExists) {
    if (!tmux_available()) {
        GTEST_SKIP() << "tmux executable is not available";
    }
    LiveTmuxServer server{"rename"};
    auto started = server.start();
    ASSERT_TRUE(started.has_value()) << started.error().display();
    const auto old_name = server.session("old");
    const auto new_name = server.session("new");

    auto created = tmux::new_session(old_name, server.root(), true, server.config());
    ASSERT_TRUE(created.has_value()) << created.error().display();

    auto old_exists = tmux::session_exists(old_name, server.config());
    ASSERT_TRUE(old_exists.has_value()) << old_exists.error().display();
    EXPECT_TRUE(*old_exists);

    auto renamed = tmux::rename_session(old_name, new_name, server.config());
    ASSERT_TRUE(renamed.has_value()) << renamed.error().display();

    auto renamed_exists = tmux::session_exists(new_name, server.config());
    ASSERT_TRUE(renamed_exists.has_value()) << renamed_exists.error().display();
    EXPECT_TRUE(*renamed_exists);

    auto killed = tmux::kill_session(new_name, server.config());
    ASSERT_TRUE(killed.has_value()) << killed.error().display();

    auto exists_after_kill = tmux::session_exists(new_name, server.config());
    ASSERT_TRUE(exists_after_kill.has_value()) << exists_after_kill.error().display();
    EXPECT_FALSE(*exists_after_kill);
}

TEST(LiveTmuxTest, CreatesWindowSplitsPaneCapturesAndKillsPane) {
    if (!tmux_available()) {
        GTEST_SKIP() << "tmux executable is not available";
    }
    LiveTmuxServer server{"pane"};
    auto started = server.start();
    ASSERT_TRUE(started.has_value()) << started.error().display();
    const auto session = server.session("pane");

    auto created =
        tmux::new_session_with_ids(session, "main", server.root(), true, server.config());
    ASSERT_TRUE(created.has_value()) << created.error().display();

    auto pane = tmux::split_pane_with_id(
        created->pane_id, server.root(), tmux::SplitDirection::kVertical, server.config());
    ASSERT_TRUE(pane.has_value()) << pane.error().display();

    auto sent =
        tmux::send_keys(*pane, "printf lazytmux-live-pane", tmux::SendEnter::kYes, server.config());
    ASSERT_TRUE(sent.has_value()) << sent.error().display();
    EXPECT_TRUE(capture_eventually_contains(*pane, server.config(), "lazytmux-live-pane"));

    auto killed = tmux::kill_pane(*pane, server.config());
    ASSERT_TRUE(killed.has_value()) << killed.error().display();

    auto panes = tmux::list_panes(created->window_id, server.config());
    ASSERT_TRUE(panes.has_value()) << panes.error().display();
    EXPECT_EQ(panes->size(), 1U);
}

TEST(LiveTmuxTest, MaterializesTwoWindowTemplate) {
    if (!tmux_available()) {
        GTEST_SKIP() << "tmux executable is not available";
    }
    LiveTmuxServer server{"template"};
    auto started = server.start();
    ASSERT_TRUE(started.has_value()) << started.error().display();
    const auto session = server.session("template");
    const auto tmpl = config::Template{.windows = {
                                           config::TemplateWindow{
                                               .name = "editor",
                                               .command = "printf lazytmux-live-editor",
                                           },
                                           config::TemplateWindow{
                                               .name = "logs",
                                               .command = "printf lazytmux-live-logs",
                                           },
                                       }};

    auto materialized =
        templates::materialize_template(session, tmpl, server.root(), server.config());
    ASSERT_TRUE(materialized.has_value()) << materialized.error().display();

    auto windows = tmux::list_windows(session, server.config());
    ASSERT_TRUE(windows.has_value()) << windows.error().display();
    ASSERT_EQ(windows->size(), 2U);

    auto editor = find_window(*windows, "editor");
    auto logs = find_window(*windows, "logs");
    ASSERT_TRUE(editor.has_value());
    ASSERT_TRUE(logs.has_value());

    auto editor_panes = tmux::list_panes(editor->id, server.config());
    ASSERT_TRUE(editor_panes.has_value()) << editor_panes.error().display();
    ASSERT_EQ(editor_panes->size(), 1U);
    EXPECT_TRUE(capture_eventually_contains(
        editor_panes->front().id, server.config(), "lazytmux-live-editor"));

    auto log_panes = tmux::list_panes(logs->id, server.config());
    ASSERT_TRUE(log_panes.has_value()) << log_panes.error().display();
    ASSERT_EQ(log_panes->size(), 1U);
    EXPECT_TRUE(
        capture_eventually_contains(log_panes->front().id, server.config(), "lazytmux-live-logs"));
}

TEST(LiveTmuxTest, CliBinaryListsAndMaterializesTemplate) {
    if (!tmux_available()) {
        GTEST_SKIP() << "tmux executable is not available";
    }
    LiveTmuxServer server{"cli_template"};
    const auto xdg_home = server.root() / "xdg";
    ScopedEnv xdg{"XDG_CONFIG_HOME", xdg_home.string()};
    auto started = server.start();
    ASSERT_TRUE(started.has_value()) << started.error().display();

    ASSERT_NO_FATAL_FAILURE(
        write_file(xdg_home / "lazytmux" / "config.toml",
                   "[templates.work]\n"
                   "windows = [\n"
                   "  { name = \"editor\", command = \"printf lazytmux-cli-editor\" },\n"
                   "  { name = \"logs\", command = \"printf lazytmux-cli-logs\" },\n"
                   "]\n"));

    auto listed = run_lazytmux(server, {"list-templates"});
    ASSERT_TRUE(listed.has_value()) << listed.error().display();
    EXPECT_EQ(listed->exit_code, 0) << listed->stderr_text;
    EXPECT_NE(listed->stdout_text.find("work\n"), std::string::npos);

    auto materialized = run_lazytmux(server, {"materialize", "work", server.root().string()});
    ASSERT_TRUE(materialized.has_value()) << materialized.error().display();
    EXPECT_EQ(materialized->exit_code, 0) << materialized->stderr_text;

    const auto session = tmux::SessionName::make("work");
    ASSERT_TRUE(session.has_value()) << session.error().display();
    auto windows = tmux::list_windows(*session, server.config());
    ASSERT_TRUE(windows.has_value()) << windows.error().display();
    ASSERT_EQ(windows->size(), 2U);

    auto editor = find_window(*windows, "editor");
    auto logs = find_window(*windows, "logs");
    ASSERT_TRUE(editor.has_value());
    ASSERT_TRUE(logs.has_value());

    auto editor_panes = tmux::list_panes(editor->id, server.config());
    ASSERT_TRUE(editor_panes.has_value()) << editor_panes.error().display();
    ASSERT_EQ(editor_panes->size(), 1U);
    EXPECT_TRUE(capture_eventually_contains(
        editor_panes->front().id, server.config(), "lazytmux-cli-editor"));

    auto log_panes = tmux::list_panes(logs->id, server.config());
    ASSERT_TRUE(log_panes.has_value()) << log_panes.error().display();
    ASSERT_EQ(log_panes->size(), 1U);
    EXPECT_TRUE(
        capture_eventually_contains(log_panes->front().id, server.config(), "lazytmux-cli-logs"));
}

TEST(LiveTmuxTest, CliBinaryRunsResurrectSaveScript) {
    if (!tmux_available()) {
        GTEST_SKIP() << "tmux executable is not available";
    }
    LiveTmuxServer server{"cli_save"};
    const auto home = server.root() / "home";
    const auto marker = server.root() / "save-marker";
    const auto script = home / ".tmux" / "plugins" / "tmux-resurrect" / "scripts" / "save.sh";
    ScopedEnv scoped_home{"HOME", home.string()};
    auto started = server.start();
    ASSERT_TRUE(started.has_value()) << started.error().display();

    ASSERT_NO_FATAL_FAILURE(write_file(script,
                                       std::string{"#!/usr/bin/env bash\n"
                                                   "printf lazytmux-cli-save > "} +
                                           marker.string() + "\n"));
    std::filesystem::permissions(script,
                                 std::filesystem::perms::owner_read |
                                     std::filesystem::perms::owner_write |
                                     std::filesystem::perms::owner_exec,
                                 std::filesystem::perm_options::replace);

    auto saved = run_lazytmux(server, {"save"});
    ASSERT_TRUE(saved.has_value()) << saved.error().display();
    EXPECT_EQ(saved->exit_code, 0) << saved->stderr_text;
    EXPECT_TRUE(file_eventually_contains(marker, "lazytmux-cli-save"));
}

TEST(LiveTmuxTest, CliBinaryAttachReplacesProcessWithTmux) {
    if (!tmux_available()) {
        GTEST_SKIP() << "tmux executable is not available";
    }
    LiveTmuxServer server{"cli_attach"};
    auto started = server.start();
    ASSERT_TRUE(started.has_value()) << started.error().display();
    const auto session = server.session("attach");

    auto created = tmux::new_session(session, server.root(), true, server.config());
    ASSERT_TRUE(created.has_value()) << created.error().display();

    auto attached = run_lazytmux(server,
                                 {"attach", std::string{session.as_str()}},
                                 io::CommandOptions{.timeout = std::chrono::milliseconds{1000}});
    ASSERT_TRUE(attached.has_value()) << attached.error().display();
    EXPECT_NE(attached->exit_code, 0);
    EXPECT_EQ(attached->stderr_text.find("session not found"), std::string::npos);
    EXPECT_EQ(attached->stderr_text.find("tmux has-session"), std::string::npos);
}

TEST(LiveTmuxTest, TuiStartsRefreshesAndHandlesGlobalKeys) {
    if (!tmux_available()) {
        GTEST_SKIP() << "tmux executable is not available";
    }
    LiveTmuxServer server{"tui"};
    auto started = server.start();
    ASSERT_TRUE(started.has_value()) << started.error().display();

    auto dependencies = tui::default_dependencies(server.config().socket);
    dependencies.app.run_config = server.config();
    dependencies.app.snapshot_lister = [] -> Result<std::vector<snapshots::Snapshot>> {
        return std::vector<snapshots::Snapshot>{};
    };

    bool loop_called = false;
    dependencies.loop = [&](App& app) -> Result<void> {
        loop_called = true;
        for (int attempt = 0; attempt < kPollAttempts && app.state().sessions().empty();
             ++attempt) {
            app.tick(attempt * 50);
            std::this_thread::sleep_for(kPollDelay);
        }
        EXPECT_FALSE(app.state().sessions().empty());

        EXPECT_TRUE(app.handle_key(ui::Key::character('r'), 100));
        EXPECT_TRUE(app.handle_key(ui::Key::character('?'), 110));
        EXPECT_NE(render_app(app).find("show help"), std::string::npos);
        EXPECT_TRUE(app.handle_key(ui::Key::named(ui::KeyCode::kEscape), 120));
        EXPECT_EQ(render_app(app).find("show help"), std::string::npos);

        EXPECT_TRUE(app.handle_key(ui::Key::character('q'), 130));
        return {};
    };

    auto exit_code = tui::run(std::move(dependencies));

    ASSERT_TRUE(exit_code.has_value()) << exit_code.error().display();
    EXPECT_EQ(*exit_code, 0);
    EXPECT_TRUE(loop_called);
}

TEST(LiveTmuxTest, GlobalSearchAttachesToExactPaneOnSelectedServer) {
    if (!tmux_available()) {
        GTEST_SKIP() << "tmux executable is not available";
    }
    LiveTmuxServer host{"search_host"};
    LiveTmuxServer target{"search_target"};
    ASSERT_TRUE(host.start());
    ASSERT_TRUE(target.start());
    const auto project = target.root() / "unique_search_project";
    write_file(host.root() / "config/lazytmux/config.toml",
               "[keys]\n\"app.global_search\" = \"Ctrl-p\"\n");
    std::filesystem::create_directories(project);
    const auto session = target.session("project");
    auto created =
        tmux::new_session_with_ids(session, "shell", target.root(), true, target.config());
    ASSERT_TRUE(created) << created.error().display();
    auto destination = tmux::split_pane_with_id(
        created->pane_id, project, tmux::SplitDirection::kHorizontal, target.config());
    ASSERT_TRUE(destination) << destination.error().display();
    ASSERT_TRUE(tmux::send_keys(
        *destination, "printf 'search-preview-marker\\n'", tmux::SendEnter::kYes, target.config()));
    ASSERT_TRUE(tmux::run_status(
        std::vector<std::string>{"select-pane", "-t", std::string{created->pane_id.as_str()}},
        target.config()));

    auto launched =
        tmux::run(std::vector<std::string>{"new-window",
                                           "-d",
                                           "-P",
                                           "-F",
                                           "#{pane_id}",
                                           "-t",
                                           std::string{host.session("bootstrap").as_str()},
                                           "/usr/bin/env",
                                           "HOME=" + (host.root() / "home").string(),
                                           "XDG_CONFIG_HOME=" + (host.root() / "config").string(),
                                           "XDG_STATE_HOME=" + (host.root() / "state").string(),
                                           "TERM=xterm-256color",
                                           lazytmux_binary(),
                                           "-S",
                                           target.config().socket.value},
                  host.config());
    ASSERT_TRUE(launched) << launched.error().display();
    while (!launched->empty() && launched->back() == '\n') {
        launched->pop_back();
    }
    auto pane = tmux::PaneId::make(*launched);
    ASSERT_TRUE(pane);
    ASSERT_TRUE(tmux::run_status(
        std::vector<std::string>{"resize-window", "-t", *launched, "-x", "120", "-y", "40"},
        host.config()));
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "[2]-Sessions"));
    ASSERT_TRUE(tmux::run_status(
        std::vector<std::string>{"send-keys", "-t", *launched, "C-p", "unique_search_project"},
        host.config()));
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "search-preview-marker"));
    ASSERT_TRUE(tmux::run_status(std::vector<std::string>{"send-keys", "-t", *launched, "Enter"},
                                 host.config()));
    bool attached = false;
    for (int attempt = 0; attempt < kPollAttempts; ++attempt) {
        auto clients = tmux::list_clients(target.config());
        auto selected = tmux::run(
            std::vector<std::string>{
                "display-message", "-p", "-t", std::string{session.as_str()}, "#{pane_id}"},
            target.config());
        if (clients &&
            std::ranges::any_of(*clients,
                                [&](const auto& client) { return client.session == session; }) &&
            selected && *selected == std::string{destination->as_str()} + "\n") {
            attached = true;
            break;
        }
        std::this_thread::sleep_for(kPollDelay);
    }
    EXPECT_TRUE(attached);
}

TEST(LiveTmuxTest, TerminalLoopManagesSessionsAndRestoresSelectedServerWhileIdle) {
    if (!tmux_available()) {
        GTEST_SKIP() << "tmux executable is not available";
    }
    LiveTmuxServer host{"terminal_host"};
    LiveTmuxServer target{"terminal_target"};
    ASSERT_TRUE(host.start().has_value());
    ASSERT_TRUE(target.start().has_value());
    const auto home = target.root() / "home";
    const char* real_plugin = std::getenv("LAZYTMUX_TEST_RESURRECT_ROOT");
    const auto snapshots_dir = target.root() / "snapshots";
    const auto plugin = home / ".tmux/plugins/tmux-resurrect";
    if (real_plugin != nullptr && *real_plugin != '\0') {
        ASSERT_TRUE(std::filesystem::is_regular_file(std::filesystem::path{real_plugin} /
                                                     "scripts/restore.sh"));
        std::filesystem::create_directories(plugin.parent_path());
        std::filesystem::create_directory_symlink(real_plugin, plugin);
    } else {
        write_file(snapshots_dir / "tmux_resurrect_20260701T120000.txt", "state\t2\n");
        write_file(plugin / "scripts/restore.sh",
                   "sleep 0.2\ntmux set-option -g @beta-restore complete\n");
        write_file(plugin / "scripts/save.sh",
                   "sleep 0.2\ntmux set-option -g @tui-save complete\n");
    }
    write_file(home / "config/lazytmux/config.toml",
               "[theme]\nfocus_border = '#123456'\nborder_style = 'double'\n");
    auto configured = tmux::run_status(
        std::vector<std::string>{"set-option", "-g", "@resurrect-dir", snapshots_dir.string()},
        target.config());
    ASSERT_TRUE(configured && *configured);
    const auto restored_session = target.session("restore_me");
    {
        auto client = tmux::run_status(
            std::vector<std::string>{"new-window",
                                     "-d",
                                     "-t",
                                     std::string{host.session("bootstrap").as_str()},
                                     "/usr/bin/env",
                                     "-u",
                                     "TMUX",
                                     "-u",
                                     "TMUX_PANE",
                                     "tmux",
                                     "-S",
                                     target.config().socket.value,
                                     "attach-session",
                                     "-t",
                                     std::string{target.session("bootstrap").as_str()}},
            host.config());
        ASSERT_TRUE(client && *client);
        bool attached = false;
        for (int attempt = 0; attempt < kPollAttempts; ++attempt) {
            const auto clients = tmux::list_clients(target.config());
            if (clients && !clients->empty()) {
                attached = true;
                break;
            }
            std::this_thread::sleep_for(kPollDelay);
        }
        ASSERT_TRUE(attached);
    }
    if (real_plugin != nullptr && *real_plugin != '\0') {
        ASSERT_TRUE(
            tmux::new_session(restored_session, target.root(), true, target.config()).has_value());
        ASSERT_TRUE(tmux::run_shell(plugin / "scripts/save.sh", target.config()).has_value());
        const auto saved = snapshots::list_snapshots_in(snapshots_dir);
        ASSERT_TRUE(saved.has_value());
        ASSERT_FALSE(saved->empty());
        ASSERT_TRUE(std::ranges::find(saved->front().session_names,
                                      std::string{restored_session.as_str()}) !=
                    saved->front().session_names.end());
        ASSERT_TRUE(tmux::kill_session(restored_session, target.config()).has_value());
    }
    configured = tmux::run_status(
        std::vector<std::string>{"set-option", "-g", "remain-on-exit", "on"}, host.config());
    ASSERT_TRUE(configured && *configured);
    auto launched =
        tmux::run(std::vector<std::string>{"new-window",
                                           "-d",
                                           "-P",
                                           "-F",
                                           "#{pane_id}",
                                           "-t",
                                           std::string{host.session("bootstrap").as_str()},
                                           "/usr/bin/env",
                                           "HOME=" + home.string(),
                                           "XDG_CONFIG_HOME=" + (home / "config").string(),
                                           "XDG_STATE_HOME=" + (home / "state").string(),
                                           "TERM=xterm-256color",
                                           lazytmux_binary(),
                                           "-S",
                                           target.config().socket.value},
                  host.config());
    ASSERT_TRUE(launched.has_value()) << launched.error().display();
    while (!launched->empty() && launched->back() == '\n') {
        launched->pop_back();
    }
    const auto pane = tmux::PaneId::make(*launched);
    ASSERT_TRUE(pane.has_value());
    const auto command = [&](std::vector<std::string> args) {
        return tmux::run_status(args, host.config());
    };
    const auto keys = [&](std::vector<std::string> keys_to_send) {
        std::vector<std::string> args{"send-keys", "-t", *launched};
        args.insert(args.end(), keys_to_send.begin(), keys_to_send.end());
        auto result = command(std::move(args));
        EXPECT_TRUE(result && *result);
    };
    ASSERT_TRUE(command({"resize-window", "-t", *launched, "-x", "120", "-y", "40"}).has_value());
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "[2]-Sessions"));
    EXPECT_TRUE(capture_eventually_contains(*pane, host.config(), "╔"));

    keys({"2", "n"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "Session name"));
    keys({"beta_session", "Enter"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "Working directory"));
    keys({"Enter"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "Created session: beta_session"));
    keys({"R"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "New session name"));
    keys({"C-u", "beta_renamed", "Enter"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "Renamed session: beta_renamed"));
    keys({"3", "n"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "Window name"));
    keys({"beta_window", "Enter"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "Working directory"));
    keys({"Enter"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "beta_window"));
    keys({"R"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "New window name"));
    keys({"C-u", "renamed_window", "Enter"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "renamed_window"));
    keys({"x"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "Kill window"));
    keys({"Right", "Enter"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "Killed window"));

    keys({"5", "l", "Enter"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "Restore snapshot"));
    keys({"Right", "Enter"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "Restore complete"));
    auto marker = tmux::run(std::vector<std::string>{"show-option", "-gqv", "@beta-restore"},
                            target.config());
    ASSERT_TRUE(marker.has_value());
    if (real_plugin != nullptr && *real_plugin != '\0') {
        auto exists = tmux::session_exists(restored_session, target.config());
        ASSERT_TRUE(exists.has_value());
        EXPECT_TRUE(*exists);
    } else {
        EXPECT_EQ(*marker, "complete\n");
    }
    marker =
        tmux::run(std::vector<std::string>{"show-option", "-gqv", "@beta-restore"}, host.config());
    ASSERT_TRUE(marker.has_value());
    EXPECT_TRUE(marker->empty());

    keys({"5", "s"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "Snapshot saved"));
    if (real_plugin == nullptr || *real_plugin == '\0') {
        marker = tmux::run(std::vector<std::string>{"show-option", "-gqv", "@tui-save"},
                           target.config());
        ASSERT_TRUE(marker);
        EXPECT_EQ(*marker, "complete\n");
        marker =
            tmux::run(std::vector<std::string>{"show-option", "-gqv", "@tui-save"}, host.config());
        ASSERT_TRUE(marker);
        EXPECT_TRUE(marker->empty());
    }
    keys({":", "new-session command_created " + target.root().string(), "Enter"});
    ASSERT_TRUE(
        capture_eventually_contains(*pane, host.config(), "Created session: command_created"));
    auto command_created = tmux::SessionName::make("command_created");
    ASSERT_TRUE(command_created);
    auto exists = tmux::session_exists(*command_created, target.config());
    ASSERT_TRUE(exists && *exists);

    ASSERT_TRUE(command({"resize-window", "-t", *launched, "-x", "80", "-y", "20"}).has_value());
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "0 View"));
    ASSERT_TRUE(command({"resize-window", "-t", *launched, "-x", "59", "-y", "17"}).has_value());
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "Terminal too small"));
    ASSERT_TRUE(command({"resize-window", "-t", *launched, "-x", "120", "-y", "40"}).has_value());
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "[2]-Sessions"));
    keys({"q"});
    bool exited = false;
    for (int attempt = 0; attempt < kPollAttempts; ++attempt) {
        const auto dead = tmux::run(
            std::vector<std::string>{
                "display-message", "-p", "-t", *launched, "#{pane_dead}:#{pane_dead_status}"},
            host.config());
        if (dead && *dead == "1:0\n") {
            exited = true;
            break;
        }
        std::this_thread::sleep_for(kPollDelay);
    }
    EXPECT_TRUE(exited);
}

TEST(LiveTmuxTest, TerminalStartsWithoutServerAndCreatesUnicodeSessionFromPaste) {
    if (!tmux_available()) {
        GTEST_SKIP() << "tmux executable is not available";
    }
    LiveTmuxServer host{"empty_host"};
    LiveTmuxServer target{"empty_target"};
    ASSERT_TRUE(host.start());
    const auto home = target.root() / "home";
    std::filesystem::create_directories(home);
    auto launched =
        tmux::run(std::vector<std::string>{"new-window",
                                           "-d",
                                           "-P",
                                           "-F",
                                           "#{pane_id}",
                                           "-t",
                                           std::string{host.session("bootstrap").as_str()},
                                           "/usr/bin/env",
                                           "HOME=" + home.string(),
                                           "XDG_CONFIG_HOME=" + (home / "config").string(),
                                           "XDG_STATE_HOME=" + (home / "state").string(),
                                           "TERM=xterm-256color",
                                           "LC_ALL=C.UTF-8",
                                           lazytmux_binary(),
                                           "-S",
                                           target.config().socket.value},
                  host.config());
    ASSERT_TRUE(launched) << launched.error().display();
    while (!launched->empty() && launched->back() == '\n') {
        launched->pop_back();
    }
    const auto pane = tmux::PaneId::make(*launched);
    ASSERT_TRUE(pane);
    ASSERT_TRUE(tmux::run_status(
        std::vector<std::string>{"resize-window", "-t", *launched, "-x", "120", "-y", "40"},
        host.config()));
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "No sessions available"));
    EXPECT_FALSE(std::filesystem::exists(target.config().socket.value));

    const auto keys = [&](std::vector<std::string> values) {
        std::vector<std::string> args{"send-keys", "-t", *launched};
        args.insert(args.end(), values.begin(), values.end());
        const auto result = tmux::run_status(args, host.config());
        EXPECT_TRUE(result && *result);
    };
    keys({"-l", "--", "\x1b[200~q\n\x1b[201~"});
    keys({"2", "n"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "Session name"));
    keys({"-l", "--", "\x1b[200~v02_界e\u0301\x1b[201~"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "v02_界"));
    EXPECT_FALSE(std::filesystem::exists(target.config().socket.value));
    keys({"BSpace", "Enter"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "Working directory"));
    keys({"Enter"});
    ASSERT_TRUE(capture_eventually_contains(*pane, host.config(), "Created session: v02_界"));
    auto sessions = tmux::list_sessions(target.config());
    ASSERT_TRUE(sessions) << sessions.error().display();
    ASSERT_EQ(sessions->size(), 1U);
    EXPECT_EQ(sessions->front().name.as_str(), "v02_界");
    keys({"q"});
}

}  // namespace
}  // namespace lazytmux
