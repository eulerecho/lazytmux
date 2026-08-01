#include <lazytmux/panels/status.hpp>
#include <lazytmux/ui/panel.hpp>

#include <string>
#include <utility>

namespace lazytmux::panels {

namespace {

constexpr PanelKind kPanel = PanelKind::kStatus;

ftxui::Element tab_label(std::string label, bool selected) {
    auto element = ftxui::text(std::move(label));
    if (selected) {
        return element | ftxui::inverted;
    }
    return element;
}

}  // namespace

StatusPanel::StatusPanel(AppState& state, tmux::CommandRunner runner, tmux::RunConfig config)
    : state_(&state), runner_(std::move(runner)), config_(std::move(config)) {}

Result<void> StatusPanel::refresh() {
    auto info = tmux::server_info(runner_, config_);
    if (!info.has_value()) {
        if (info.error().kind() == ErrorKind::kPending) {
            return {};
        }
        auto error = std::move(info).error();
        state_->set_refresh_error(kPanel, error);
        return std::unexpected(std::move(error));
    }

    auto clients = tmux::list_clients(runner_, config_);
    if (!clients.has_value()) {
        if (clients.error().kind() == ErrorKind::kPending) {
            return {};
        }
        auto error = std::move(clients).error();
        state_->set_refresh_error(kPanel, error);
        return std::unexpected(std::move(error));
    }

    state_->set_server_info(*info);
    state_->replace_clients(std::move(*clients));
    state_->clear_refresh_error(kPanel);
    return {};
}

std::optional<ui::Action> StatusPanel::handle_key(const ui::Key& key) {
    if (key == ui::Key::named(ui::KeyCode::kArrowRight) ||
        key == ui::Key::named(ui::KeyCode::kTab)) {
        tab_ = tab_ == StatusTab::kServer ? StatusTab::kClients : StatusTab::kServer;
        return std::nullopt;
    }
    if (key == ui::Key::named(ui::KeyCode::kArrowLeft)) {
        tab_ = tab_ == StatusTab::kServer ? StatusTab::kClients : StatusTab::kServer;
        return std::nullopt;
    }
    return std::nullopt;
}

ftxui::Element StatusPanel::render(bool focused) const {
    auto body = tab_ == StatusTab::kServer ? render_server() : render_clients();
    return ftxui::vbox({
        ui::render_panel_title("Status", focused),
        ftxui::hbox({
            tab_label(" server ", tab_ == StatusTab::kServer),
            ftxui::text(" "),
            tab_label(" clients ", tab_ == StatusTab::kClients),
        }),
        ftxui::separator(),
        std::move(body) | ftxui::flex,
        ui::render_footer("", state_->refresh_error(kPanel), state_->theme),
    });
}

StatusTab StatusPanel::tab() const noexcept {
    return tab_;
}

void StatusPanel::set_tab(StatusTab tab) noexcept {
    tab_ = tab;
}

ftxui::Element StatusPanel::render_server() const {
    const auto& info = state_->server_info();
    if (!info.has_value()) {
        return ftxui::text("No server info") | ftxui::center;
    }

    return ftxui::vbox({
        ftxui::text("server pid: " + std::to_string(info->server_pid)),
        ftxui::text("sessions: " + std::to_string(info->session_count)),
        ftxui::text("started: " + std::to_string(info->start_time_unix)),
    });
}

ftxui::Element StatusPanel::render_clients() const {
    const auto& clients = state_->clients();
    if (clients.empty()) {
        return ftxui::text("No clients") | ftxui::center;
    }

    std::vector<ftxui::Element> rows;
    rows.reserve(clients.size());
    for (const auto& client : clients) {
        rows.push_back(ftxui::hbox({
            ftxui::text(std::to_string(client.pid)) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 8),
            ftxui::text(std::string{client.session.as_str()}) |
                ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 18),
            ftxui::text(std::string{client.tty.as_str()}) |
                ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 18),
            ftxui::text(client.term) | ftxui::flex,
        }));
    }
    return ftxui::vbox(std::move(rows));
}

}  // namespace lazytmux::panels
