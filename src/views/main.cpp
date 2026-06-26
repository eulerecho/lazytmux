#include <lazytmux/ansi.hpp>
#include <lazytmux/ui/panel.hpp>
#include <lazytmux/views/main.hpp>

#include <algorithm>
#include <string>
#include <utility>

namespace lazytmux::views {

namespace {

constexpr PanelKind kPanel = PanelKind::kMain;

}  // namespace

MainView::MainView(AppState& state,
                   tmux::CommandRunner runner,
                   tmux::RunConfig run_config,
                   MainViewConfig view_config)
    : state_(&state),
      runner_(std::move(runner)),
      run_config_(std::move(run_config)),
      view_config_(view_config) {}

Result<void> MainView::refresh() {
    if (!state_->selected_pane().has_value()) {
        state_->clear_refresh_error(kPanel);
        return {};
    }
    if (selected_is_current_pane()) {
        cache_.reset();
        state_->clear_refresh_error(kPanel);
        return {};
    }
    if (cache_valid()) {
        return {};
    }

    auto content = tmux::capture_pane(*state_->selected_pane(), runner_, run_config_);
    ++capture_count_;
    if (!content.has_value()) {
        auto error = std::move(content).error();
        state_->set_refresh_error(kPanel, error);
        return std::unexpected(std::move(error));
    }
    if (content->size() > view_config_.max_capture_bytes) {
        Error error{
            ErrorKind::kExternalCommandFailure,
            "captured pane output exceeded view limit of " +
                std::to_string(view_config_.max_capture_bytes) + " bytes",
        };
        state_->set_refresh_error(kPanel, error);
        return std::unexpected(std::move(error));
    }

    cache_ = CacheEntry{
        .pane = *state_->selected_pane(),
        .refresh_token = state_->capture_refresh_token(),
        .content = std::move(*content),
    };
    state_->clear_refresh_error(kPanel);
    return {};
}

ftxui::Element MainView::render(bool focused) const {
    return ftxui::vbox({
        lazytmux::ui::render_panel_title("Pane Capture", focused),
        ftxui::separator(),
        render_body() | ftxui::flex,
    });
}

ftxui::Element MainView::render_body() const {
    const auto* error = state_->refresh_error(kPanel);
    if (error == nullptr) {
        return render_content();
    }
    return ftxui::vbox({
        render_content() | ftxui::flex,
        lazytmux::ui::render_footer("", error),
    });
}

std::uint32_t MainView::capture_count() const noexcept {
    return capture_count_;
}

bool MainView::cache_valid() const {
    return cache_.has_value() && state_->selected_pane().has_value() &&
           !selected_is_current_pane() && cache_->pane == *state_->selected_pane() &&
           cache_->refresh_token == state_->capture_refresh_token();
}

bool MainView::selected_is_current_pane() const {
    return view_config_.current_pane.has_value() && state_->selected_pane().has_value() &&
           *view_config_.current_pane == *state_->selected_pane();
}

ftxui::Element MainView::render_content() const {
    if (selected_is_current_pane()) {
        return ftxui::text("Current lazytmux pane") | ftxui::center;
    }
    if (!state_->selected_pane().has_value() && !cache_.has_value()) {
        return ftxui::text("No selected pane") | ftxui::center;
    }
    if (!cache_.has_value()) {
        return ftxui::text("No capture yet") | ftxui::center;
    }

    return ansi::render(cache_->content) | ftxui::frame;
}

}  // namespace lazytmux::views
