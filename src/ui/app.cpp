#include <lazytmux/ui/app.hpp>

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

namespace lazytmux::ui {

namespace {

std::optional<std::string> tag_for(std::string tag) {
    if (tag.empty()) {
        return std::nullopt;
    }
    return tag;
}

}  // namespace

App::App() {
    dispatcher_.on<Quit>([this](const Quit&) { quit_requested_ = true; });
    dispatcher_.on<FocusNext>([this](const FocusNext&) { (void)focus_.next(); });
    dispatcher_.on<FocusPrevious>([this](const FocusPrevious&) { (void)focus_.prev(); });
    dispatcher_.on<FocusPanel>(
        [this](const FocusPanel& action) { (void)focus_.focus(PanelId{action.id}); });
    dispatcher_.on<OpenPopup>([this](const OpenPopup& action) { (void)open_popup(action.id); });
    dispatcher_.on<ClosePopup>([this](const ClosePopup& action) {
        if (action.id.empty()) {
            (void)close_top_popup();
            return;
        }
        (void)close_popup(action.id);
    });
    dispatcher_.on<ShowNotification>([this](const ShowNotification& action) {
        (void)notifications_.push(NotificationRequest{
            .text = action.message,
            .severity = NotificationSeverity::kInfo,
            .created_ms = last_event_time_ms_,
            .ttl_ms = 3000,
            .tag = tag_for(action.tag),
        });
    });
}

void App::register_panel(PanelSpec panel) {
    focus_.add(panel.id);
    panels_.push_back(std::move(panel));
}

void App::register_popup(PopupSpec popup) {
    popups_.push_back(std::move(popup));
}

void App::set_panel_layout(PanelLayoutRenderer layout) {
    panel_layout_ = std::move(layout);
}

void App::set_theme(config::Theme theme) {
    theme_ = theme;
}

void App::set_minimum_size(int width, int height) {
    min_width_ = std::max(1, width);
    min_height_ = std::max(1, height);
}

bool App::open_popup(const std::string& id) {
    if (popup_by_id(id) == nullptr) {
        return false;
    }
    if (std::ranges::find(popup_stack_, id) == popup_stack_.end()) {
        popup_stack_.push_back(id);
    }
    return true;
}

bool App::close_popup(const std::string& id) {
    const auto old_size = popup_stack_.size();
    std::erase(popup_stack_, id);
    return popup_stack_.size() != old_size;
}

bool App::close_top_popup() {
    if (popup_stack_.empty()) {
        return false;
    }
    popup_stack_.pop_back();
    return true;
}

bool App::handle_event(const ftxui::Event& event, std::int64_t now_ms) {
    const auto key = input_decoder_.decode(event);
    if (!key.has_value()) {
        return false;
    }
    return handle_key(*key, now_ms);
}

bool App::handle_key(const Key& key, std::int64_t now_ms) {
    last_event_time_ms_ = now_ms;
    if (auto action = keymap_.handle_key(active_scope(), key, now_ms); action.has_value()) {
        dispatcher_.dispatch(std::move(*action));
        return true;
    }

    if (const auto popup = top_popup(); popup.has_value()) {
        auto* spec = popup_by_id(*popup);
        if (spec == nullptr || !spec->handle_key) {
            return false;
        }
        const auto result = spec->handle_key(key);
        if (!result.handled) {
            return false;
        }
        if (result.should_close) {
            (void)close_popup(*popup);
        }
        if (result.action.has_value()) {
            dispatcher_.dispatch(std::move(*result.action));
            return true;
        }
        return true;
    }

    auto* panel = focused_panel();
    if (panel == nullptr || !panel->handle_key) {
        return false;
    }
    if (auto action = panel->handle_key(key); action.has_value()) {
        dispatcher_.dispatch(std::move(*action));
        return true;
    }
    return false;
}

void App::tick(std::int64_t now_ms) {
    notifications_.sweep(now_ms);
}

ftxui::Element App::render(int width, int height) const {
    if (width < min_width_ || height < min_height_) {
        return render_too_small(width, height);
    }

    auto base = notifications_.empty() ? render_panels()
                                       : ftxui::vbox({
                                             render_panels() | ftxui::flex,
                                             render_notifications(),
                                         });

    base = std::move(base) | ftxui::color(theme_color(theme_.body_text));
    const auto popup = top_popup();
    if (!popup.has_value()) {
        return base;
    }

    const auto* spec = popup_by_id(*popup);
    if (spec == nullptr || !spec->render) {
        return base;
    }

    return ftxui::dbox({
        base,
        spec->render(true) | ftxui::borderDouble | ftxui::center,
    });
}

KeyMap& App::keymap() noexcept {
    return keymap_;
}

Dispatcher& App::dispatcher() noexcept {
    return dispatcher_;
}

NotificationStore& App::notifications() noexcept {
    return notifications_;
}

FocusOrder& App::focus() noexcept {
    return focus_;
}

const FocusOrder& App::focus() const noexcept {
    return focus_;
}

bool App::quit_requested() const noexcept {
    return quit_requested_;
}

std::optional<std::string> App::top_popup() const {
    if (popup_stack_.empty()) {
        return std::nullopt;
    }
    return popup_stack_.back();
}

KeyScope App::active_scope() const {
    if (const auto popup = top_popup(); popup.has_value()) {
        return KeyScope{"popup:" + *popup};
    }
    if (const auto current = focus_.current(); current.has_value()) {
        return KeyScope{std::string{current->as_str()}};
    }
    return KeyScope::global();
}

PanelSpec* App::focused_panel() {
    const auto current = focus_.current();
    if (!current.has_value()) {
        return nullptr;
    }
    const auto it =
        std::ranges::find_if(panels_, [&](const PanelSpec& panel) { return panel.id == *current; });
    if (it == panels_.end()) {
        return nullptr;
    }
    return &*it;
}

const PanelSpec* App::focused_panel() const {
    const auto current = focus_.current();
    if (!current.has_value()) {
        return nullptr;
    }
    const auto it =
        std::ranges::find_if(panels_, [&](const PanelSpec& panel) { return panel.id == *current; });
    if (it == panels_.end()) {
        return nullptr;
    }
    return &*it;
}

PopupSpec* App::popup_by_id(const std::string& id) {
    const auto it =
        std::ranges::find_if(popups_, [&](const PopupSpec& popup) { return popup.id == id; });
    if (it == popups_.end()) {
        return nullptr;
    }
    return &*it;
}

const PopupSpec* App::popup_by_id(const std::string& id) const {
    const auto it =
        std::ranges::find_if(popups_, [&](const PopupSpec& popup) { return popup.id == id; });
    if (it == popups_.end()) {
        return nullptr;
    }
    return &*it;
}

ftxui::Element App::render_too_small(int width, int height) const {
    return ftxui::vbox({
               ftxui::text("Terminal too small") | ftxui::bold,
               ftxui::text("Minimum size: " + std::to_string(min_width_) + "x" +
                           std::to_string(min_height_)),
               ftxui::text("Current size: " + std::to_string(width) + "x" + std::to_string(height)),
           }) |
           ftxui::center;
}

ftxui::Element App::render_panels() const {
    std::vector<RenderedPanel> rendered;
    rendered.reserve(panels_.size());
    const auto current = focus_.current();
    for (const auto& panel : panels_) {
        const bool focused = current.has_value() && panel.id == *current;
        auto element = panel.render ? panel.render(focused) : ftxui::text(std::string{});
        rendered.push_back(RenderedPanel{
            .id = panel.id,
            .focused = focused,
            .element = std::move(element),
        });
    }
    if (rendered.empty()) {
        return ftxui::text("No panels") | ftxui::center;
    }
    if (panel_layout_) {
        return panel_layout_(std::move(rendered));
    }
    return render_default_panels(std::move(rendered));
}

ftxui::Element App::render_default_panels(std::vector<RenderedPanel> panels) const {
    std::vector<ftxui::Element> rendered;
    rendered.reserve(panels.size());
    for (auto& panel : panels) {
        if (panel.focused) {
            rendered.push_back(std::move(panel.element) | ftxui::borderDouble | ftxui::flex);
        } else {
            rendered.push_back(std::move(panel.element) | ftxui::border | ftxui::flex);
        }
    }
    if (rendered.size() > 3U) {
        const auto split = (rendered.size() + 1U) / 2U;
        std::vector<ftxui::Element> top;
        std::vector<ftxui::Element> bottom;
        top.reserve(split);
        bottom.reserve(rendered.size() - split);
        for (std::size_t i = 0; i < rendered.size(); ++i) {
            if (i < split) {
                top.push_back(std::move(rendered[i]) | ftxui::flex);
            } else {
                bottom.push_back(std::move(rendered[i]) | ftxui::flex);
            }
        }
        return ftxui::vbox({
            ftxui::hbox(std::move(top)) | ftxui::flex,
            ftxui::hbox(std::move(bottom)) | ftxui::flex,
        });
    }
    return ftxui::hbox(std::move(rendered));
}

ftxui::Element App::render_notifications() const {
    if (notifications_.empty()) {
        return ftxui::text(std::string{});
    }

    std::vector<ftxui::Element> rows;
    rows.push_back(ftxui::separator());
    for (const auto& notification : notifications_.active()) {
        auto accent = theme_.accent_info;
        if (notification.severity == NotificationSeverity::kWarning) {
            accent = theme_.accent_warn;
        } else if (notification.severity == NotificationSeverity::kError) {
            accent = theme_.accent_error;
        }
        rows.push_back(ftxui::text(notification.text) | ftxui::color(theme_color(accent)));
    }
    return ftxui::vbox(std::move(rows));
}

}  // namespace lazytmux::ui
