#pragma once

#include <lazytmux/tmux/commands.hpp>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <thread>

namespace lazytmux::tmux {

/// @brief Cache for read-only tmux queries executed by one cancellable worker.
/// @note Results expire after 500 ms. At most 64 entries and 16 MiB of stdout are retained.
///       The returned runner must only be used for queries, and cannot outlive this object.
class QueryCache {
public:
    /// @brief Start a worker for one selected server; destruction cancels and joins it.
    QueryCache(CommandRunner source, RunConfig config);
    /// @brief Return cached data immediately; an unseen query returns kPending and is queued.
    [[nodiscard]] CommandRunner runner();
    /// @brief Mark cached results stale after a tmux mutation.
    void invalidate();
    /// @brief Number of completed queries, used by the UI to detect changed data.
    [[nodiscard]] std::uint64_t revision() const;

private:
    using Clock = std::chrono::steady_clock;
    struct Entry {
        std::optional<Result<std::string>> result;
        Clock::time_point updated{};
        Clock::time_point accessed{};
        bool queued{};
    };
    [[nodiscard]] Result<std::string> read(std::span<const std::string> args);
    void work(std::stop_token stop);
    void evict(const std::vector<std::string>& keep);

    CommandRunner source_;
    RunConfig config_;
    mutable std::mutex mutex_;
    std::condition_variable_any wake_;
    std::map<std::vector<std::string>, Entry> entries_;
    std::uint64_t revision_{};
    std::uint64_t generation_{};
    std::jthread worker_;
};

}  // namespace lazytmux::tmux
