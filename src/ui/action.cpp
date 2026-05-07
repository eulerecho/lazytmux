#include <lazytmux/ui/action.hpp>

#include <utility>

namespace lazytmux::ui {

void Dispatcher::dispatch(Action action) {
    enqueue(std::move(action));
    if (!dispatching_) {
        drain();
    }
}

void Dispatcher::enqueue(Action action) {
    pending_.push_back(std::move(action));
}

void Dispatcher::drain() {
    dispatching_ = true;
    while (!pending_.empty()) {
        auto action = std::move(pending_.front());
        pending_.pop_front();

        const auto& handler = handlers_[action.index()];
        if (handler.has_value()) {
            (*handler)(action);
        }
    }
    dispatching_ = false;
}

}  // namespace lazytmux::ui
