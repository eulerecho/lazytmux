#include <lazytmux/ui/action.hpp>

#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace lazytmux::ui {
namespace {

TEST(DispatcherTest, DispatchInvokesExactMatchingHandler) {
    Dispatcher dispatcher;
    int focus_next_count = 0;
    int refresh_count = 0;
    dispatcher.on<FocusNext>([&](const FocusNext&) { ++focus_next_count; });
    dispatcher.on<Refresh>([&](const Refresh&) { ++refresh_count; });

    dispatcher.dispatch(FocusNext{});

    EXPECT_EQ(focus_next_count, 1);
    EXPECT_EQ(refresh_count, 0);
}

TEST(DispatcherTest, PayloadReachesHandlerUnchanged) {
    Dispatcher dispatcher;
    std::string popup_id;
    dispatcher.on<OpenPopup>([&](const OpenPopup& action) { popup_id = action.id; });

    dispatcher.dispatch(OpenPopup{.id = "help"});

    EXPECT_EQ(popup_id, "help");
}

TEST(DispatcherTest, MissingHandlerIsNoop) {
    Dispatcher dispatcher;
    bool handled = false;
    dispatcher.on<Quit>([&](const Quit&) { handled = true; });

    dispatcher.dispatch(FocusPrevious{});

    EXPECT_FALSE(handled);
}

TEST(DispatcherTest, HandlerCanEnqueueFollowUpAction) {
    Dispatcher dispatcher;
    std::vector<std::string> seen;
    dispatcher.on<OpenPopup>([&](const OpenPopup& action) {
        seen.push_back("open:" + action.id);
        dispatcher.enqueue(ShowNotification{.tag = "popup", .message = "opened"});
    });
    dispatcher.on<ShowNotification>(
        [&](const ShowNotification& action) { seen.push_back(action.tag + ":" + action.message); });

    dispatcher.dispatch(OpenPopup{.id = "help"});

    ASSERT_EQ(seen.size(), 2U);
    EXPECT_EQ(seen[0], "open:help");
    EXPECT_EQ(seen[1], "popup:opened");
}

}  // namespace
}  // namespace lazytmux::ui
