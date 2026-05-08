#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

/// @file
/// @brief In-memory notification store with TTL and tagged replacement.

namespace lazytmux::ui {

enum class NotificationSeverity {
    kInfo,
    kWarning,
    kError,
};

using NotificationId = std::uint64_t;

struct Notification {
    NotificationId id{};
    std::string text;
    NotificationSeverity severity{NotificationSeverity::kInfo};
    std::int64_t created_ms{};
    std::int64_t ttl_ms{};
    std::optional<std::string> tag;
};

struct NotificationRequest {
    std::string text;
    NotificationSeverity severity{NotificationSeverity::kInfo};
    std::int64_t created_ms{};
    std::int64_t ttl_ms{3000};
    std::optional<std::string> tag;
};

class NotificationStore {
public:
    /// @brief Add a notification or replace the existing notification with the same tag.
    [[nodiscard]] NotificationId push(NotificationRequest request);

    /// @brief Drop notifications whose TTL has elapsed at @p now_ms.
    void sweep(std::int64_t now_ms);

    [[nodiscard]] std::span<const Notification> active() const noexcept;
    [[nodiscard]] bool empty() const noexcept;

private:
    [[nodiscard]] std::vector<Notification>::iterator find_tag(const std::string& tag);

    std::vector<Notification> notifications_;
    NotificationId next_id_{1};
};

}  // namespace lazytmux::ui
