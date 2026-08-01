#include <lazytmux/snapshots/restore.hpp>
#include <lazytmux/snapshots/save.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <thread>
#include <unistd.h>

namespace lazytmux::snapshots {
namespace {

class TempDir {
public:
    TempDir() {
        path_ = std::filesystem::temp_directory_path() /
                ("lazytmux-snapshot-restore-test-" + std::to_string(::getpid()));
        std::filesystem::remove_all(path_);
        std::filesystem::create_directories(path_);
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    ~TempDir() {
        std::filesystem::remove_all(path_);
    }

    [[nodiscard]] const std::filesystem::path& path() const noexcept {
        return path_;
    }

private:
    std::filesystem::path path_;
};

std::filesystem::path write_script(const std::filesystem::path& dir, std::string_view body) {
    const auto script = dir / "restore.sh";
    std::ofstream out(script);
    out << body;
    out.close();
    std::filesystem::permissions(script,
                                 std::filesystem::perms::owner_exec |
                                     std::filesystem::perms::owner_read |
                                     std::filesystem::perms::owner_write);
    return script;
}

TEST(SnapshotRestoreTest, LocateRestoreScriptFindsFirstExistingCandidate) {
    TempDir tmp;
    const auto missing = tmp.path() / "missing.sh";
    const auto script = write_script(tmp.path(), "exit 0\n");

    auto found = locate_restore_script(RestoreConfig{
        .shell = "/bin/bash",
        .script_candidates = {missing, script},
    });
    ASSERT_TRUE(found.has_value()) << found.error().display();
    EXPECT_EQ(*found, script);
}

TEST(SnapshotSaveTest, TargetsSelectedSocketAndTreatsStderrAsFailure) {
    TempDir tmp;
    auto runner = tmux::CommandRunner{
        .run = [](std::span<const std::string> args,
                  const tmux::RunConfig& config) -> Result<std::string> {
            EXPECT_EQ(config.socket.value, "chosen");
            EXPECT_EQ(args.back(), "#{socket_path}");
            return "/tmp/selected socket;literal.sock\n";
        },
        .run_status = {},
    };
    tmux::RunConfig config;
    config.socket = tmux::SocketSelection::named("chosen");
    const auto script = write_script(
        tmp.path(),
        "[ \"$TMUX\" = '/tmp/selected socket;literal.sock,0,0' ] && [ -z \"$TMUX_PANE\" ]\n");
    auto saved = save_snapshot(runner, config, {script});
    ASSERT_TRUE(saved) << saved.error().display();
    write_script(tmp.path(), "echo save-failed >&2; exit 0\n");
    saved = save_snapshot(runner, config, {script});
    ASSERT_FALSE(saved);
    EXPECT_EQ(saved.error().kind(), ErrorKind::kExternalCommandFailure);
    EXPECT_NE(saved.error().message().find("save-failed"), std::string_view::npos);
}

TEST(SnapshotRestoreTest, RestoreUpdatesLastSymlinkAndRunsScript) {
    TempDir tmp;
    const auto snapshot = tmp.path() / "tmux_resurrect_20260415T004643.txt";
    std::ofstream(snapshot) << "state\t2\n";
    const auto marker = tmp.path() / "marker";
    const auto script = write_script(tmp.path(), "printf restored > " + marker.string() + "\n");

    auto restored = restore_snapshot(snapshot,
                                     RestoreConfig{
                                         .shell = "/bin/bash",
                                         .script_candidates = {script},
                                     });
    ASSERT_TRUE(restored.has_value()) << restored.error().display();
    EXPECT_EQ(std::filesystem::read_symlink(tmp.path() / "last"), snapshot);
    std::ifstream in(marker);
    std::string text;
    in >> text;
    EXPECT_EQ(text, "restored");
}

TEST(SnapshotRestoreTest, NonzeroScriptExitReturnsError) {
    TempDir tmp;
    const auto snapshot = tmp.path() / "tmux_resurrect_20260415T004643.txt";
    std::ofstream(snapshot) << "state\t2\n";
    const auto script = write_script(tmp.path(), "echo nope >&2\nexit 7\n");

    auto restored = restore_snapshot(snapshot,
                                     RestoreConfig{
                                         .shell = "/bin/bash",
                                         .script_candidates = {script},
                                     });
    ASSERT_FALSE(restored.has_value());
    EXPECT_EQ(restored.error().kind(), ErrorKind::kExternalCommandFailure);
    EXPECT_NE(restored.error().message().find("exit 7"), std::string_view::npos);
}

TEST(SnapshotRestoreTest, SelectedSocketIsPassedWithoutShellInterpolation) {
    TempDir tmp;
    const auto snapshot = tmp.path() / "tmux_resurrect_20260415T004643.txt";
    std::ofstream(snapshot) << "state\t2\n";
    const auto script = write_script(
        tmp.path(),
        "[ \"$TMUX\" = '/tmp/selected socket;literal.sock,0,0' ] && [ -z \"$TMUX_PANE\" ]\n");
    RestoreConfig config;
    config.script_candidates = {script};
    config.socket_path = "/tmp/selected socket;literal.sock";
    const auto restored = restore_snapshot(snapshot, config);
    ASSERT_TRUE(restored.has_value()) << restored.error().display();
}

TEST(SnapshotRestoreTest, TimeoutRollsBackLastSymlink) {
    TempDir tmp;
    const auto snapshot = tmp.path() / "tmux_resurrect_20260415T004643.txt";
    std::ofstream(snapshot) << "state\t2\n";
    const auto previous = tmp.path() / "previous.txt";
    std::filesystem::create_symlink(previous, tmp.path() / "last");
    RestoreConfig config;
    config.script_candidates = {write_script(tmp.path(), "exec 1>&- 2>&-; sleep 2\n")};
    config.command_options.timeout = std::chrono::milliseconds{40};
    const auto restored = restore_snapshot(snapshot, config);
    ASSERT_FALSE(restored.has_value());
    EXPECT_EQ(restored.error().kind(), ErrorKind::kTimeout);
    EXPECT_EQ(std::filesystem::read_symlink(tmp.path() / "last"), previous);
}

TEST(SnapshotRestoreTest, CancellingActiveWorkerRollsBackLastLink) {
    TempDir tmp;
    const auto snapshot = tmp.path() / "snapshot.txt";
    std::ofstream(snapshot) << "state\t2\n";
    const auto previous = tmp.path() / "previous.txt";
    const auto marker = tmp.path() / "started";
    std::filesystem::create_symlink(previous, tmp.path() / "last");
    RestoreConfig config;
    config.script_candidates = {
        write_script(tmp.path(), "touch " + marker.string() + "; sleep 10\n")};
    RestoreWorker worker{snapshot, config};
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
    while (!std::filesystem::exists(marker) && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    ASSERT_TRUE(std::filesystem::exists(marker));
    worker.request_stop();
    while (!worker.ready() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    auto result = worker.try_take();
    ASSERT_TRUE(result);
    ASSERT_FALSE(*result);
    EXPECT_EQ(result->error().kind(), ErrorKind::kCancelled);
    EXPECT_EQ(std::filesystem::read_symlink(tmp.path() / "last"), previous);
}

TEST(SnapshotRestoreTest, ScriptErrorsAreNotReportedAsSuccessEvenWithZeroExit) {
    TempDir tmp;
    const auto snapshot = tmp.path() / "tmux_resurrect_20260415T004643.txt";
    std::ofstream(snapshot) << "state\t2\n";
    RestoreConfig config;
    config.script_candidates = {
        write_script(tmp.path(), "echo 'ambiguous redirect' >&2; exit 0\n")};
    const auto restored = restore_snapshot(snapshot, config);
    ASSERT_FALSE(restored.has_value());
    EXPECT_EQ(restored.error().kind(), ErrorKind::kExternalCommandFailure);
    EXPECT_NE(restored.error().message().find("ambiguous redirect"), std::string_view::npos);
    EXPECT_FALSE(std::filesystem::is_symlink(tmp.path() / "last"));
}

TEST(SnapshotRestoreTest, MissingSnapshotReturnsErrorBeforeRunningScript) {
    TempDir tmp;
    const auto snapshot = tmp.path() / "tmux_resurrect_20260415T004643.txt";
    const auto marker = tmp.path() / "marker";
    const auto script = write_script(tmp.path(), "printf restored > " + marker.string() + "\n");

    auto restored = restore_snapshot(snapshot,
                                     RestoreConfig{
                                         .shell = "/bin/bash",
                                         .script_candidates = {script},
                                     });
    ASSERT_FALSE(restored.has_value());
    EXPECT_NE(restored.error().message().find("not found"), std::string_view::npos);
    EXPECT_FALSE(std::filesystem::exists(marker));
    EXPECT_FALSE(std::filesystem::exists(tmp.path() / "last"));
}

TEST(SnapshotRestoreTest, MissingScriptDoesNotReplaceLastSymlink) {
    TempDir tmp;
    const auto previous = tmp.path() / "tmux_resurrect_20260101T000000.txt";
    const auto snapshot = tmp.path() / "tmux_resurrect_20260415T004643.txt";
    std::ofstream(previous) << "state\t2\n";
    std::ofstream(snapshot) << "state\t2\n";
    std::filesystem::create_symlink(previous, tmp.path() / "last");

    auto restored = restore_snapshot(snapshot,
                                     RestoreConfig{
                                         .shell = "/bin/bash",
                                         .script_candidates = {tmp.path() / "missing.sh"},
                                     });
    ASSERT_FALSE(restored.has_value());
    EXPECT_NE(restored.error().message().find("not found"), std::string_view::npos);
    EXPECT_EQ(std::filesystem::read_symlink(tmp.path() / "last"), previous);
}

TEST(SnapshotRestoreTest, UnsupportedPathsLeaveLastAndScriptUntouched) {
    TempDir tmp;
    for (const std::string name : {"has space", "has\ttab", "has*glob"}) {
        const auto dir = tmp.path() / name;
        std::filesystem::create_directory(dir);
        const auto snapshot = dir / "tmux_resurrect_20260415T004643.txt";
        const auto previous = dir / "previous.txt";
        const auto marker = tmp.path() / "marker";
        std::ofstream(snapshot) << "state\t2\n";
        std::ofstream(previous) << "state\t1\n";
        std::filesystem::create_symlink(previous, dir / "last");
        RestoreConfig config;
        config.script_candidates = {write_script(tmp.path(), "touch " + marker.string())};
        const auto result = restore_snapshot(snapshot, config);
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().kind(), ErrorKind::kInvalidInput);
        EXPECT_EQ(std::filesystem::read_symlink(dir / "last"), previous);
        EXPECT_FALSE(std::filesystem::exists(marker));
    }
}

TEST(SnapshotRestoreTest, FailedScriptWarnsAboutPartialTmuxChanges) {
    TempDir tmp;
    const auto snapshot = tmp.path() / "tmux_resurrect_20260415T004643.txt";
    std::ofstream(snapshot) << "state\t2\n";
    RestoreConfig config;
    config.script_candidates = {write_script(tmp.path(), "exit 7")};
    const auto result = restore_snapshot(snapshot, config);
    ASSERT_FALSE(result);
    EXPECT_NE(result.error().message().find("partial changes"), std::string_view::npos);
    EXPECT_FALSE(std::filesystem::exists(tmp.path() / "last"));
}

TEST(SnapshotRestoreTest, AsyncWorkerDeliversResult) {
    TempDir tmp;
    const auto snapshot = tmp.path() / "tmux_resurrect_20260415T004643.txt";
    std::ofstream(snapshot) << "state\t2\n";
    const auto script = write_script(tmp.path(), "exit 0\n");

    auto worker = restore_async(snapshot,
                                RestoreConfig{
                                    .shell = "/bin/bash",
                                    .script_candidates = {script},
                                });

    std::optional<Result<void>> result;
    for (int i = 0; i < 100; ++i) {
        result = worker.try_take();
        if (result) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
    ASSERT_TRUE(result.has_value());
    EXPECT_TRUE(result->has_value()) << result->error().display();
}

}  // namespace
}  // namespace lazytmux::snapshots
