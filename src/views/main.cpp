#include <lazytmux/views/main.hpp>

#include <lazytmux/ui/panel.hpp>

#include <algorithm>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace lazytmux::views {

namespace {

constexpr PanelKind kPanel = PanelKind::kMain;

std::vector<std::string> split_lines(const std::string& content) {
    std::vector<std::string> rows;
    std::istringstream stream{content};
    std::string line;
    while (std::getline(stream, line)) {
        rows.push_back(line);
    }
    if (rows.empty()) {
        rows.push_back("");
    }
    return rows;
}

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
        render_content() | ftxui::flex,
        lazytmux::ui::render_footer("capture view", state_->refresh_error(kPanel)),
    });
}

std::uint32_t MainView::capture_count() const noexcept {
    return capture_count_;
}

bool MainView::cache_valid() const {
    return cache_.has_value() && state_->selected_pane().has_value() &&
           cache_->pane == *state_->selected_pane() &&
           cache_->refresh_token == state_->capture_refresh_token();
}

ftxui::Element MainView::render_content() const {
    if (!state_->selected_pane().has_value() && !cache_.has_value()) {
        return ftxui::text("No selected pane") | ftxui::center;
    }
    if (!cache_.has_value()) {
        return ftxui::text("No capture yet") | ftxui::center;
    }

    const auto lines = split_lines(cache_->content);
    std::vector<ftxui::Element> rows;
    rows.reserve(lines.size());
    for (const auto& line : lines) {
        rows.push_back(ftxui::text(line));
    }
    return ftxui::vbox(std::move(rows));
}

}  // namespace lazytmux::views
