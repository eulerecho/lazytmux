#include <lazytmux/tmux/query_cache.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <gtest/gtest.h>
#include <mutex>
#include <thread>

namespace lazytmux::tmux {
namespace {

template <typename Predicate>
bool eventually(Predicate predicate) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
    do {
        if (predicate()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    } while (std::chrono::steady_clock::now() < deadline);
    return false;
}

TEST(QueryCacheTest, ReturnsImmediatelyAndCancelsInFlightQueryOnDestruction) {
    std::atomic<bool> started{false};
    std::atomic<bool> cancelled{false};
    std::mutex mutex;
    std::condition_variable_any wake;
    CommandRunner source{
        .run = [&](std::span<const std::string>, const RunConfig& config) -> Result<std::string> {
            EXPECT_EQ(config.socket.value, "selected");
            std::unique_lock lock{mutex};
            started = true;
            wake.wait(lock, config.command_options.stop_token, [] { return false; });
            cancelled = config.command_options.stop_token.stop_requested();
            return std::unexpected(Error{ErrorKind::kCancelled, "cancelled"});
        },
        .run_status = {},
    };
    {
        QueryCache cache{
            source, RunConfig{.socket = SocketSelection::named("selected"), .command_options = {}}};
        const std::vector<std::string> args{"list-sessions"};
        const auto before = std::chrono::steady_clock::now();
        auto result = cache.runner().run(args, {});
        EXPECT_LT(std::chrono::steady_clock::now() - before, std::chrono::milliseconds{100});
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().kind(), ErrorKind::kPending);
        ASSERT_TRUE(eventually([&] { return started.load(); }));
    }
    EXPECT_TRUE(cancelled.load());
}

TEST(QueryCacheTest, InvalidatingDuringQueryDiscardsItsStaleResult) {
    std::atomic<int> calls{0};
    std::atomic<bool> release{false};
    CommandRunner source{
        .run = [&](std::span<const std::string>, const RunConfig& config) -> Result<std::string> {
            const int call = ++calls;
            while (!release && !config.command_options.stop_token.stop_requested()) {
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
            return std::to_string(call);
        },
        .run_status = {},
    };
    QueryCache cache{source, {}};
    const std::vector<std::string> args{"capture-pane"};
    auto runner = cache.runner();
    EXPECT_FALSE(runner.run(args, {}));
    ASSERT_TRUE(eventually([&] { return calls.load() == 1; }));
    cache.invalidate();
    release = true;
    ASSERT_TRUE(eventually([&] {
        auto result = runner.run(args, {});
        return result && *result == "2";
    }));
    EXPECT_EQ(cache.revision(), 1U);
}

}  // namespace
}  // namespace lazytmux::tmux
