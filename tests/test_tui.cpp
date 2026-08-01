#include <lazytmux/frecency_store.hpp>
#include <lazytmux/tui.hpp>

#include <cstdlib>
#include <deque>
#include <expected>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <span>
#include <string>
#include <unistd.h>
#include <utility>
#include <vector>

namespace lazytmux::tui {
namespace {

struct RecordedCall {
    std::vector<std::string> args;
    tmux::RunConfig config;
};

struct FakeRunner {
    std::vector<RecordedCall> output_calls;
    std::vector<RecordedCall> status_calls;
    std::deque<Result<std::string>> outputs;
    std::deque<Result<bool>> statuses;

    [[nodiscard]] tmux::CommandRunner command_runner() {
        return tmux::CommandRunner{
            .run = [this](std::span<const std::string> args,
                          const tmux::RunConfig& config) -> Result<std::string> {
                output_calls.push_back(RecordedCall{
                    .args = std::vector<std::string>{args.begin(), args.end()},
                    .config = config,
                });
                if (!outputs.empty()) {
                    auto result = std::move(outputs.front());
                    outputs.pop_front();
                    return result;
                }
                return "";
            },
            .run_status = [this](std::span<const std::string> args,
                                 const tmux::RunConfig& config) -> Result<bool> {
                status_calls.push_back(RecordedCall{
                    .args = std::vector<std::string>{args.begin(), args.end()},
                    .config = config,
                });
                if (!statuses.empty()) {
                    auto result = std::move(statuses.front());
                    statuses.pop_front();
                    return result;
                }
                return true;
            },
        };
    }
};

struct Harness {
    FakeRunner runner;
    std::vector<std::vector<std::string>> exec_calls;
    Result<void> exec_result{};

    [[nodiscard]] Dependencies dependencies() {
        runner.outputs.push_back(std::string{"12899|||1|||1776464199\n"});
        runner.outputs.push_back(std::string{"46640|||dev|||/dev/pts/2|||xterm-256color\n"});
        runner.outputs.push_back(std::string{"$1|||dev|||1|||0|||100\n"});
        runner.outputs.push_back(std::string{"dev|||0|||@1|||editor|||1|||1\n"});
        runner.outputs.push_back(std::string{"@1|||0|||%1|||nvim|||/repo|||1\n"});
        runner.outputs.push_back(std::string{"ready\n"});

        return Dependencies{
            .app =
                AppDependencies{
                    .tmux_runner = runner.command_runner(),
                    .run_config = {},
                    .snapshot_lister = [] -> Result<std::vector<snapshots::Snapshot>> {
                        return std::vector<snapshots::Snapshot>{};
                    },
                    .template_materializer = {},
                    .snapshot_restorer = {},
                    .snapshot_deleter = {},
                    .session_visit_recorder = {},
                    .current_pane = {},
                },
            .replace_process = [this](std::span<const std::string> argv) -> Result<void> {
                exec_calls.emplace_back(argv.begin(), argv.end());
                return exec_result;
            },
            .loop = {},
        };
    }
};

class ScopedEnv {
public:
    ScopedEnv(const char* name, const char* value) : name_(name) {
        if (const char* previous = std::getenv(name); previous != nullptr) {
            had_previous_ = true;
            previous_ = previous;
        }
        setenv(name, value, 1);
    }

    ~ScopedEnv() {
        if (!had_previous_) {
            unsetenv(name_.c_str());
            return;
        }
        setenv(name_.c_str(), previous_.c_str(), 1);
    }

private:
    std::string name_;
    bool had_previous_{};
    std::string previous_;
};

TEST(TuiDependenciesTest, ReadsCurrentPaneFromEnvironment) {
    ScopedEnv tmux{"TMUX", "/tmp/tmux-1000/default,12345,7"};
    ScopedEnv pane{"TMUX_PANE", "%7"};

    auto dependencies = default_dependencies(tmux::SocketSelection{});

    EXPECT_TRUE(dependencies.app.inside_tmux);
    ASSERT_TRUE(dependencies.app.current_pane.has_value());
    EXPECT_EQ(dependencies.app.current_pane->as_str(), "%7");
}

TEST(TuiDependenciesTest, ReadsSavedSessionVisitsAtStartup) {
    const auto dir = std::filesystem::temp_directory_path() /
                     ("lazytmux-startup-frecency-" + std::to_string(::getpid()));
    ScopedEnv state_home{"XDG_STATE_HOME", dir.c_str()};
    const auto name = tmux::SessionName::from_validated("visited");
    frecency::Index index;
    index.visit(name, frecency::unix_now());
    const auto saved = frecency::save_index(index, dir / "lazytmux" / "frecency.json");
    ASSERT_TRUE(saved.has_value());
    const auto dependencies = default_dependencies(tmux::SocketSelection{});
    ASSERT_TRUE(dependencies.app.frecency_index.has_value());
    EXPECT_EQ(dependencies.app.frecency_index->entries().at(name).visits, 1U);
    std::filesystem::remove_all(dir);
}

TEST(TuiDependenciesTest, LoadsThemeAndWarnsOnMalformedConfig) {
    const auto dir = std::filesystem::temp_directory_path() /
                     ("lazytmux-startup-theme-" + std::to_string(::getpid()));
    ScopedEnv config_home{"XDG_CONFIG_HOME", dir.c_str()};
    std::filesystem::create_directories(dir / "lazytmux");
    const auto path = dir / "lazytmux" / "config.toml";
    {
        std::ofstream file{path};
        file << "[theme]\nfocus_border = '#123456'\n";
    }
    auto dependencies = default_dependencies(tmux::SocketSelection{});
    EXPECT_EQ(dependencies.app.theme.focus_border, (Rgb{0x12, 0x34, 0x56}));
    {
        std::ofstream file{path};
        file << "[theme\n";
    }
    dependencies = default_dependencies(tmux::SocketSelection{});
    EXPECT_EQ(dependencies.app.theme, config::Theme{});
    EXPECT_FALSE(dependencies.app.startup_warnings.empty());
    std::filesystem::remove_all(dir);
}

TEST(TuiRunTest, RefreshesBeforeRunningLoop) {
    Harness harness;
    auto dependencies = harness.dependencies();
    bool loop_called = false;
    dependencies.loop = [&](App& app) -> Result<void> {
        loop_called = true;
        EXPECT_FALSE(app.state().sessions().empty());
        EXPECT_TRUE(app.handle_key(ui::Key::character('q'), 100));
        return {};
    };

    auto exit_code = run(std::move(dependencies));

    ASSERT_TRUE(exit_code.has_value()) << exit_code.error().display();
    EXPECT_EQ(*exit_code, 0);
    EXPECT_TRUE(loop_called);
    EXPECT_TRUE(harness.exec_calls.empty());
}

TEST(TuiRunTest, SnapshotReadErrorDoesNotBlockSessionManagement) {
    Harness harness;
    auto dependencies = harness.dependencies();
    dependencies.app.snapshot_lister = []() -> Result<std::vector<snapshots::Snapshot>> {
        return std::unexpected(Error{ErrorKind::kIo, "snapshot directory unreadable"});
    };
    dependencies.loop = [](App& app) -> Result<void> {
        EXPECT_FALSE(app.state().sessions().empty());
        EXPECT_NE(app.state().refresh_error(PanelKind::kSnapshots), nullptr);
        EXPECT_TRUE(app.handle_key(ui::Key::character('q'), 100));
        return {};
    };
    EXPECT_TRUE(run(std::move(dependencies)).has_value());
}

TEST(TuiDependenciesTest, HostingPaneIsNotReusedForAnotherServer) {
    ScopedEnv tmux{"TMUX", "/tmp/lazytmux-host.sock,12345,7"};
    ScopedEnv pane{"TMUX_PANE", "%7"};
    const auto other = default_dependencies(tmux::SocketSelection::path("/tmp/other.sock"));
    EXPECT_FALSE(other.app.inside_tmux);
    EXPECT_FALSE(other.app.current_pane.has_value());
    const auto same = default_dependencies(tmux::SocketSelection::path("/tmp/lazytmux-host.sock"));
    EXPECT_TRUE(same.app.inside_tmux);
    ASSERT_TRUE(same.app.current_pane.has_value());
    EXPECT_EQ(same.app.current_pane->as_str(), "%7");
}

TEST(TuiRunTest, ReplacesProcessForExitRequestAfterLoop) {
    Harness harness;
    auto dependencies = harness.dependencies();
    dependencies.loop = [](App& app) -> Result<void> {
        return app.handle_action(
            actions::AttachSession{.session = tmux::SessionName::from_validated("dev")}, 100);
    };

    auto exit_code = run(std::move(dependencies));

    ASSERT_TRUE(exit_code.has_value()) << exit_code.error().display();
    EXPECT_EQ(*exit_code, 0);
    ASSERT_EQ(harness.exec_calls.size(), 1U);
    EXPECT_EQ(harness.exec_calls[0],
              (std::vector<std::string>{"tmux", "attach-session", "-t", "dev"}));
}

TEST(TuiRunTest, UnavailableServerEntersRecoverableEmptyState) {
    Harness harness;
    auto dependencies = harness.dependencies();
    dependencies.app.tmux_runner = tmux::CommandRunner{
        .run = [](std::span<const std::string>, const tmux::RunConfig&) -> Result<std::string> {
            return std::unexpected(
                Error{ErrorKind::kExternalCommandFailure, "tmux server unavailable"});
        },
        .run_status = [](std::span<const std::string>, const tmux::RunConfig&) -> Result<bool> {
            return std::unexpected(
                Error{ErrorKind::kExternalCommandFailure, "tmux server unavailable"});
        },
    };
    bool loop_called = false;
    dependencies.loop = [&](App& app) -> Result<void> {
        loop_called = true;
        EXPECT_TRUE(app.state().sessions().empty());
        EXPECT_NE(app.state().refresh_error(PanelKind::kSessions), nullptr);
        EXPECT_TRUE(app.handle_key(ui::Key::character('q'), 100));
        return {};
    };

    auto exit_code = run(std::move(dependencies));

    ASSERT_TRUE(exit_code.has_value());
    EXPECT_TRUE(loop_called);
    EXPECT_TRUE(harness.exec_calls.empty());
}

TEST(TuiRunTest, MissingExecutableDoesNotEnterLoop) {
    Harness harness;
    auto dependencies = harness.dependencies();
    dependencies.app.tmux_runner.run = [](std::span<const std::string>,
                                          const tmux::RunConfig&) -> Result<std::string> {
        return std::unexpected(Error{ErrorKind::kNotFound, "tmux executable not found"});
    };
    bool loop_called = false;
    dependencies.loop = [&](App&) -> Result<void> {
        loop_called = true;
        return {};
    };
    const auto result = run(std::move(dependencies));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().kind(), ErrorKind::kNotFound);
    EXPECT_FALSE(loop_called);
}

TEST(TuiRunTest, ReportsExecFailure) {
    Harness harness;
    harness.exec_result = std::unexpected(Error{ErrorKind::kIo, "execvp tmux failed"});
    auto dependencies = harness.dependencies();
    dependencies.loop = [](App& app) -> Result<void> {
        return app.handle_action(
            actions::AttachSession{.session = tmux::SessionName::from_validated("dev")}, 100);
    };

    auto exit_code = run(std::move(dependencies));

    ASSERT_FALSE(exit_code.has_value());
    EXPECT_NE(exit_code.error().message().find("execvp tmux failed"), std::string_view::npos);
}

}  // namespace
}  // namespace lazytmux::tui
