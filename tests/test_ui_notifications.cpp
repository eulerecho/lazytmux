#include <lazytmux/ui/notifications.hpp>

#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <utility>

namespace lazytmux::ui {
namespace {

NotificationRequest note(std::string text, std::int64_t created_ms = 100) {
    return NotificationRequest{
        .text = std::move(text),
        .severity = NotificationSeverity::kInfo,
        .created_ms = created_ms,
        .ttl_ms = 1000,
        .tag = std::nullopt,
    };
}

TEST(NotificationStoreTest, UntaggedNotificationsStack) {
    NotificationStore store;

    const auto first = store.push(note("one"));
    const auto second = store.push(note("two"));

    ASSERT_EQ(store.active().size(), 2U);
    EXPECT_NE(first, second);
    EXPECT_EQ(store.active()[0].text, "one");
    EXPECT_EQ(store.active()[1].text, "two");
}

TEST(NotificationStoreTest, TaggedNotificationReplacesPreviousSameTag) {
    NotificationStore store;
    auto first = note("first");
    first.tag = "refresh";
    auto second = note("second", 200);
    second.tag = "refresh";

    const auto first_id = store.push(std::move(first));
    const auto second_id = store.push(std::move(second));

    ASSERT_EQ(store.active().size(), 1U);
    EXPECT_NE(first_id, second_id);
    EXPECT_EQ(store.active()[0].id, second_id);
    EXPECT_EQ(store.active()[0].text, "second");
    ASSERT_TRUE(store.active()[0].tag.has_value());
    EXPECT_EQ(*store.active()[0].tag, "refresh");
}

TEST(NotificationStoreTest, ExpiredNotificationIsRemoved) {
    NotificationStore store;
    (void)store.push(note("short"));

    store.sweep(1100);

    EXPECT_TRUE(store.empty());
}

TEST(NotificationStoreTest, NonExpiredNotificationRemains) {
    NotificationStore store;
    (void)store.push(note("short"));

    store.sweep(1099);

    ASSERT_EQ(store.active().size(), 1U);
    EXPECT_EQ(store.active()[0].text, "short");
}

TEST(NotificationStoreTest, SeverityIsPreserved) {
    NotificationStore store;
    auto warning = note("careful");
    warning.severity = NotificationSeverity::kWarning;

    (void)store.push(std::move(warning));

    ASSERT_EQ(store.active().size(), 1U);
    EXPECT_EQ(store.active()[0].severity, NotificationSeverity::kWarning);
}

TEST(NotificationStoreTest, TaggedReplacementPreservesUnrelatedOrder) {
    NotificationStore store;
    auto tagged = note("old");
    tagged.tag = "refresh";
    auto replacement = note("new");
    replacement.tag = "refresh";
    (void)store.push(note("before"));
    (void)store.push(std::move(tagged));
    (void)store.push(note("after"));

    (void)store.push(std::move(replacement));

    ASSERT_EQ(store.active().size(), 3U);
    EXPECT_EQ(store.active()[0].text, "before");
    EXPECT_EQ(store.active()[1].text, "new");
    EXPECT_EQ(store.active()[2].text, "after");
}

}  // namespace
}  // namespace lazytmux::ui
