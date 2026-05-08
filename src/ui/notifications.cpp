#include <lazytmux/ui/notifications.hpp>

#include <algorithm>
#include <utility>

namespace lazytmux::ui {

NotificationId NotificationStore::push(NotificationRequest request) {
    auto notification = Notification{
        .id = next_id_++,
        .text = std::move(request.text),
        .severity = request.severity,
        .created_ms = request.created_ms,
        .ttl_ms = request.ttl_ms,
        .tag = std::move(request.tag),
    };

    if (notification.tag.has_value()) {
        if (auto it = find_tag(*notification.tag); it != notifications_.end()) {
            *it = std::move(notification);
            return it->id;
        }
    }

    notifications_.push_back(std::move(notification));
    return notifications_.back().id;
}

void NotificationStore::sweep(std::int64_t now_ms) {
    std::erase_if(notifications_, [&](const Notification& notification) {
        return now_ms - notification.created_ms >= notification.ttl_ms;
    });
}

std::span<const Notification> NotificationStore::active() const noexcept {
    return notifications_;
}

bool NotificationStore::empty() const noexcept {
    return notifications_.empty();
}

std::vector<Notification>::iterator NotificationStore::find_tag(const std::string& tag) {
    return std::ranges::find_if(notifications_, [&](const Notification& notification) {
        return notification.tag.has_value() && *notification.tag == tag;
    });
}

}  // namespace lazytmux::ui
