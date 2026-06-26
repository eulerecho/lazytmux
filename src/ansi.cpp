#include <lazytmux/ansi.hpp>

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

namespace lazytmux::ansi {

namespace {

[[nodiscard]] BasicColor color_from_index(int index, bool bright) {
    return static_cast<BasicColor>(index + (bright ? 8 : 0));
}

[[nodiscard]] std::uint8_t color_byte(int value) {
    if (value < 0) {
        return 0;
    }
    if (value > 255) {
        return 255;
    }
    return static_cast<std::uint8_t>(value);
}

[[nodiscard]] int parse_param(std::string_view value) {
    if (value.empty()) {
        return 0;
    }
    int out = 0;
    const auto* begin = value.data();
    const auto* end = value.data() + value.size();
    const auto [ptr, ec] = std::from_chars(begin, end, out);
    if (ec != std::errc{} || ptr != end) {
        return 0;
    }
    return out;
}

[[nodiscard]] std::vector<int> parse_params(std::string_view params) {
    if (params.empty()) {
        return {0};
    }

    std::vector<int> out;
    std::size_t start = 0;
    while (start <= params.size()) {
        const auto end = params.find(';', start);
        if (end == std::string_view::npos) {
            out.push_back(parse_param(params.substr(start)));
            break;
        }
        out.push_back(parse_param(params.substr(start, end - start)));
        start = end + 1U;
    }
    return out;
}

void apply_sgr(Style& style, std::string_view params) {
    const auto codes = parse_params(params);
    for (std::size_t index = 0; index < codes.size(); ++index) {
        const auto code = codes[index];
        if (code == 0) {
            style = Style{};
        } else if (code == 1) {
            style.bold = true;
        } else if (code == 22) {
            style.bold = false;
        } else if (code == 39) {
            style.foreground.reset();
        } else if (code == 49) {
            style.background.reset();
        } else if (code >= 30 && code <= 37) {
            style.foreground = to_ftxui_color(color_from_index(code - 30, false));
        } else if (code >= 40 && code <= 47) {
            style.background = to_ftxui_color(color_from_index(code - 40, false));
        } else if (code >= 90 && code <= 97) {
            style.foreground = to_ftxui_color(color_from_index(code - 90, true));
        } else if (code >= 100 && code <= 107) {
            style.background = to_ftxui_color(color_from_index(code - 100, true));
        } else if ((code == 38 || code == 48) && index + 1U < codes.size()) {
            auto& target = code == 38 ? style.foreground : style.background;
            const auto mode = codes[index + 1U];
            if (mode == 5 && index + 2U < codes.size()) {
                target = ftxui::Color{
                    static_cast<ftxui::Color::Palette256>(color_byte(codes[index + 2U]))};
                index += 2U;
            } else if (mode == 2 && index + 4U < codes.size()) {
                target = ftxui::Color::RGB(color_byte(codes[index + 2U]),
                                           color_byte(codes[index + 3U]),
                                           color_byte(codes[index + 4U]));
                index += 4U;
            } else {
                ++index;
            }
        }
    }
}

void append_span(Line& line, Style style, std::string text) {
    if (text.empty()) {
        return;
    }
    if (!line.spans.empty() && line.spans.back().style == style) {
        line.spans.back().text += text;
        return;
    }
    line.spans.push_back(Span{.text = std::move(text), .style = std::move(style)});
}

ftxui::Element render_span(const Span& span) {
    auto element = ftxui::text(span.text);
    if (span.style.bold) {
        element = element | ftxui::bold;
    }
    if (span.style.foreground.has_value()) {
        element = element | ftxui::color(*span.style.foreground);
    }
    if (span.style.background.has_value()) {
        element = element | ftxui::bgcolor(*span.style.background);
    }
    return element;
}

}  // namespace

std::vector<Line> parse(std::string_view input) {
    std::vector<Line> lines;
    Line current;
    Style style;
    std::string text;

    const auto flush = [&] {
        append_span(current, style, std::move(text));
        text.clear();
    };

    std::size_t i = 0;
    while (i < input.size()) {
        const char ch = input[i];
        if (ch == '\x1b' && i + 1U < input.size() && input[i + 1U] == '[') {
            const auto sgr_end = input.find('m', i + 2U);
            if (sgr_end == std::string_view::npos) {
                text.push_back(ch);
                ++i;
                continue;
            }
            flush();
            apply_sgr(style, input.substr(i + 2U, sgr_end - (i + 2U)));
            i = sgr_end + 1U;
            continue;
        }
        if (ch == '\n') {
            flush();
            lines.push_back(std::move(current));
            current = Line{};
            ++i;
            continue;
        }
        if (ch == '\r') {
            text.clear();
            current.spans.clear();
            ++i;
            continue;
        }
        text.push_back(ch);
        ++i;
    }

    flush();
    lines.push_back(std::move(current));
    return lines;
}

ftxui::Color to_ftxui_color(BasicColor color) noexcept {
    switch (color) {
        case BasicColor::kBlack:
            return ftxui::Color::Black;
        case BasicColor::kRed:
            return ftxui::Color::Red;
        case BasicColor::kGreen:
            return ftxui::Color::Green;
        case BasicColor::kYellow:
            return ftxui::Color::Yellow;
        case BasicColor::kBlue:
            return ftxui::Color::Blue;
        case BasicColor::kMagenta:
            return ftxui::Color::Magenta;
        case BasicColor::kCyan:
            return ftxui::Color::Cyan;
        case BasicColor::kWhite:
            return ftxui::Color::GrayLight;
        case BasicColor::kBrightBlack:
            return ftxui::Color::GrayDark;
        case BasicColor::kBrightRed:
            return ftxui::Color::RedLight;
        case BasicColor::kBrightGreen:
            return ftxui::Color::GreenLight;
        case BasicColor::kBrightYellow:
            return ftxui::Color::YellowLight;
        case BasicColor::kBrightBlue:
            return ftxui::Color::BlueLight;
        case BasicColor::kBrightMagenta:
            return ftxui::Color::MagentaLight;
        case BasicColor::kBrightCyan:
            return ftxui::Color::CyanLight;
        case BasicColor::kBrightWhite:
            return ftxui::Color::White;
    }
    return ftxui::Color::Default;
}

ftxui::Element render(std::string_view input) {
    std::vector<ftxui::Element> rows;
    for (const auto& line : parse(input)) {
        if (line.spans.empty()) {
            rows.push_back(ftxui::text(""));
            continue;
        }
        std::vector<ftxui::Element> spans;
        spans.reserve(line.spans.size());
        for (const auto& span : line.spans) {
            spans.push_back(render_span(span));
        }
        rows.push_back(ftxui::hbox(std::move(spans)));
    }
    return ftxui::vbox(std::move(rows));
}

}  // namespace lazytmux::ansi
