#pragma once

#include <lazytmux/error.hpp>

#include <chrono>
#include <exception>
#include <functional>
#include <future>
#include <optional>
#include <stop_token>
#include <thread>
#include <utility>

namespace lazytmux::io {

/// @brief One cancellable background operation. Destruction requests stop and joins.
/// @note The operation must propagate its token to bounded subprocesses.
class Task {
public:
    /// @brief Start an operation; exceptions become internal errors in its result.
    explicit Task(std::function<Result<void>(std::stop_token)> operation) {
        std::promise<Result<void>> promise;
        result_ = promise.get_future();
        thread_ = std::jthread([operation = std::move(operation),
                                promise = std::move(promise)](std::stop_token stop) mutable {
            try {
                promise.set_value(operation(stop));
            } catch (const std::exception& error) {
                promise.set_value(std::unexpected(Error{ErrorKind::kInternal, error.what()}));
            } catch (...) {
                promise.set_value(
                    std::unexpected(Error{ErrorKind::kInternal, "background operation failed"}));
            }
        });
    }

    /// @brief Request cancellation without waiting for the operation.
    void request_stop() {
        thread_.request_stop();
    }

    /// @brief Take the completed result once, or return empty while it is pending.
    [[nodiscard]] std::optional<Result<void>> try_take() {
        if (!result_.valid() ||
            result_.wait_for(std::chrono::seconds{0}) != std::future_status::ready) {
            return std::nullopt;
        }
        return result_.get();
    }

private:
    std::future<Result<void>> result_;
    std::jthread thread_;
};

}  // namespace lazytmux::io
