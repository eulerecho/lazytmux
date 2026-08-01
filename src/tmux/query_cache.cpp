#include <lazytmux/tmux/query_cache.hpp>

#include <algorithm>
#include <exception>
#include <utility>

namespace lazytmux::tmux {

QueryCache::QueryCache(CommandRunner source, RunConfig config)
    : source_(std::move(source)),
      config_(std::move(config)),
      worker_([this](std::stop_token stop) { work(stop); }) {}

CommandRunner QueryCache::runner() {
    return {
        .run = [this](std::span<const std::string> args, const RunConfig&) { return read(args); },
        .run_status = [](std::span<const std::string>, const RunConfig&) -> Result<bool> {
            return std::unexpected(
                Error{ErrorKind::kInternal, "query cache cannot execute mutations"});
        },
    };
}

Result<std::string> QueryCache::read(std::span<const std::string> args) {
    const std::vector<std::string> key{args.begin(), args.end()};
    std::lock_guard lock{mutex_};
    auto& entry = entries_[key];
    entry.accessed = Clock::now();
    if (entry.accessed - entry.updated >= std::chrono::milliseconds{500}) {
        entry.queued = true;
        wake_.notify_one();
    }
    auto result = entry.result.value_or(
        Result<std::string>{std::unexpected(Error{ErrorKind::kPending, "Loading tmux data"})});
    evict(key);
    return result;
}

void QueryCache::invalidate() {
    std::lock_guard lock{mutex_};
    ++generation_;
    for (auto& [key, entry] : entries_) {
        (void)key;
        entry.updated = {};
    }
}

std::uint64_t QueryCache::revision() const {
    std::lock_guard lock{mutex_};
    return revision_;
}

void QueryCache::evict(const std::vector<std::string>& keep) {
    std::size_t bytes = 0;
    for (const auto& [key, entry] : entries_) {
        (void)key;
        if (entry.result && *entry.result) {
            bytes += (**entry.result).size();
        }
    }
    while (entries_.size() > 64 || bytes > 16U * 1024U * 1024U) {
        auto oldest = entries_.end();
        for (auto it = entries_.begin(); it != entries_.end(); ++it) {
            if (it->first != keep &&
                (oldest == entries_.end() || it->second.accessed < oldest->second.accessed)) {
                oldest = it;
            }
        }
        if (oldest == entries_.end()) {
            break;
        }
        if (oldest->second.result && *oldest->second.result) {
            bytes -= (**oldest->second.result).size();
        }
        entries_.erase(oldest);
    }
}

void QueryCache::work(std::stop_token stop) {
    auto config = config_;
    config.command_options.stop_token = stop;
    while (!stop.stop_requested()) {
        std::unique_lock lock{mutex_};
        wake_.wait(lock, stop, [this] {
            return std::ranges::any_of(entries_,
                                       [](const auto& item) { return item.second.queued; });
        });
        if (stop.stop_requested()) {
            return;
        }
        const auto item =
            std::ranges::find_if(entries_, [](const auto& entry) { return entry.second.queued; });
        const auto key = item->first;
        const auto generation = generation_;
        item->second.queued = false;
        lock.unlock();
        Result<std::string> result;
        try {
            result = source_.run(key, config);
        } catch (const std::exception& error) {
            result = std::unexpected(Error{ErrorKind::kInternal, error.what()});
        } catch (...) {
            result = std::unexpected(Error{ErrorKind::kInternal, "tmux query failed"});
        }
        lock.lock();
        if (auto found = entries_.find(key); found != entries_.end()) {
            if (generation == generation_) {
                found->second.result = std::move(result);
                found->second.updated = Clock::now();
                found->second.queued = false;
                ++revision_;
                evict(key);
            }
        }
    }
}

}  // namespace lazytmux::tmux
