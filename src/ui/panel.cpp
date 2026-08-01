#include <lazytmux/ui/panel.hpp>

#include <algorithm>
#include <array>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/screen.hpp>
#include <memory>
#include <string>
#include <utility>

namespace lazytmux::ui {

namespace {

class TitledBorder final : public ftxui::Node {
public:
    TitledBorder(ftxui::Element title,
                 ftxui::Element content,
                 std::optional<ftxui::Color> border_color,
                 config::BorderStyle style)
        : Node(ftxui::Elements{std::move(content), std::move(title)}),
          border_color_(border_color),
          style_(style) {}

    void ComputeRequirement() override {
        Node::ComputeRequirement();
        requirement_ = children_[0]->requirement();
        requirement_.min_x += 2;
        requirement_.min_y += 2;
        requirement_.min_x = std::max(requirement_.min_x, children_[1]->requirement().min_x + 2);
        requirement_.focused.box.x_min++;
        requirement_.focused.box.x_max++;
        requirement_.focused.box.y_min++;
        requirement_.focused.box.y_max++;
    }

    void SetBox(ftxui::Box box) override {
        Node::SetBox(box);

        auto title_box = ftxui::Box{
            .x_min = box.x_min + 1,
            .x_max = std::min(box.x_max - 1, box.x_min + children_[1]->requirement().min_x),
            .y_min = box.y_min,
            .y_max = box.y_min,
        };
        children_[1]->SetBox(title_box);

        box.x_min++;
        box.x_max--;
        box.y_min++;
        box.y_max--;
        children_[0]->SetBox(box);
    }

    void Render(ftxui::Screen& screen) override {
        children_[0]->Render(screen);
        if (box_.x_min >= box_.x_max || box_.y_min >= box_.y_max) {
            return;
        }

        const auto glyphs = border_glyphs();
        screen.at(box_.x_min, box_.y_min) = glyphs[0];
        screen.at(box_.x_max, box_.y_min) = glyphs[1];
        screen.at(box_.x_min, box_.y_max) = glyphs[2];
        screen.at(box_.x_max, box_.y_max) = glyphs[3];

        for (int x = box_.x_min + 1; x < box_.x_max; ++x) {
            auto& top = screen.PixelAt(x, box_.y_min);
            auto& bottom = screen.PixelAt(x, box_.y_max);
            top.character = glyphs[4];
            bottom.character = glyphs[5];
            top.automerge = false;
            bottom.automerge = false;
        }
        for (int y = box_.y_min + 1; y < box_.y_max; ++y) {
            auto& left = screen.PixelAt(box_.x_min, y);
            auto& right = screen.PixelAt(box_.x_max, y);
            left.character = glyphs[6];
            right.character = glyphs[7];
            left.automerge = false;
            right.automerge = false;
        }

        if (!border_color_.has_value()) {
            children_[1]->Render(screen);
            return;
        }
        for (int x = box_.x_min; x <= box_.x_max; ++x) {
            screen.PixelAt(x, box_.y_min).foreground_color = *border_color_;
            screen.PixelAt(x, box_.y_max).foreground_color = *border_color_;
        }
        for (int y = box_.y_min; y <= box_.y_max; ++y) {
            screen.PixelAt(box_.x_min, y).foreground_color = *border_color_;
            screen.PixelAt(box_.x_max, y).foreground_color = *border_color_;
        }
        children_[1]->Render(screen);
    }

private:
    std::array<const char*, 8> border_glyphs() const {
        switch (style_) {
            case config::BorderStyle::kRounded:
                return {"╭", "╮", "╰", "╯", "─", "─", "│", "│"};
            case config::BorderStyle::kDouble:
                return {"╔", "╗", "╚", "╝", "═", "═", "║", "║"};
            case config::BorderStyle::kThick:
                return {"┏", "┓", "┗", "┛", "━", "━", "┃", "┃"};
            case config::BorderStyle::kQuadrantInside:
                return {"▗", "▖", "▝", "▘", "▄", "▀", "▐", "▌"};
            case config::BorderStyle::kQuadrantOutside:
                return {"▛", "▜", "▙", "▟", "▀", "▄", "▌", "▐"};
            case config::BorderStyle::kPlain:
                return {"┌", "┐", "└", "┘", "─", "─", "│", "│"};
        }
        return {"┌", "┐", "└", "┘", "─", "─", "│", "│"};
    }

    std::optional<ftxui::Color> border_color_;
    config::BorderStyle style_;
};

}  // namespace

std::optional<KeyEvent> filter_key_event(const Key& key) {
    if (key.code == KeyCode::kChar) {
        return KeyEvent{.code = KeyEvent::Code::Char, .ch = key.ch, .ctrl = key.ctrl};
    }
    if (key.code == KeyCode::kBackspace) {
        return KeyEvent{.code = KeyEvent::Code::Backspace};
    }
    if (key.code == KeyCode::kEnter) {
        return KeyEvent{.code = KeyEvent::Code::Enter};
    }
    if (key.code == KeyCode::kEscape) {
        return KeyEvent{.code = KeyEvent::Code::Esc};
    }
    return std::nullopt;
}

bool apply_filter_key(FilterState& filter, const Key& key) {
    if (key.code == KeyCode::kText) {
        return filter.insert_text(key.text);
    }
    const auto event = filter_key_event(key);
    if (!event.has_value()) {
        return false;
    }
    return filter.handle_key(*event);
}

ftxui::Element render_footer(std::string_view fallback,
                             const Error* error,
                             const config::Theme& theme) {
    if (error != nullptr) {
        return ftxui::text("error: " + std::string{error->message()}) |
               ftxui::color(theme_color(theme.accent_error));
    }
    return ftxui::text(std::string{fallback}) | ftxui::color(theme_color(theme.status_text));
}

ftxui::Element render_panel_title(std::string_view title, bool focused) {
    auto element = ftxui::text(std::string{title});
    if (focused) {
        return element | ftxui::bold | ftxui::inverted;
    }
    return element | ftxui::bold;
}

ftxui::Element render_scrollable_rows(ftxui::Elements rows) {
    return ftxui::vbox(std::move(rows)) | ftxui::vscroll_indicator | ftxui::yframe | ftxui::flex;
}

ftxui::Element render_titled_border(ftxui::Element title,
                                    ftxui::Element content,
                                    std::optional<ftxui::Color> border_color,
                                    config::BorderStyle style) {
    return std::make_shared<TitledBorder>(
        std::move(title), std::move(content), border_color, style);
}

void CommandMetadata::add(std::string scope, std::string key, std::string description) {
    commands_.push_back(popups::HelpCommand{
        .scope = std::move(scope),
        .key = std::move(key),
        .description = std::move(description),
    });
}

std::span<const popups::HelpCommand> CommandMetadata::commands() const noexcept {
    return commands_;
}

std::vector<popups::HelpCommand> CommandMetadata::into_commands() && {
    return std::move(commands_);
}

}  // namespace lazytmux::ui
