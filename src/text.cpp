#include <lazytmux/text.hpp>

#include <algorithm>
#include <utf8proc.h>

namespace lazytmux::text {
namespace {

std::size_t decode(std::string_view value, std::size_t offset, utf8proc_int32_t& codepoint) {
    const auto count = utf8proc_iterate(
        reinterpret_cast<const utf8proc_uint8_t*>(value.data() + offset),
        static_cast<utf8proc_ssize_t>(std::min<std::size_t>(4, value.size() - offset)),
        &codepoint);
    if (count < 0) {
        codepoint = 0xfffd;
        return 1;
    }
    return static_cast<std::size_t>(count);
}

}  // namespace

std::string single_line(std::string_view value) {
    std::string out;
    utf8proc_int32_t previous_codepoint = 0;
    for (std::size_t offset = 0; offset < value.size();) {
        utf8proc_int32_t codepoint = 0;
        offset += decode(value, offset, codepoint);
        if (codepoint == '\n' && previous_codepoint == '\r') {
            previous_codepoint = codepoint;
            continue;
        }
        previous_codepoint = codepoint;
        if (codepoint == '\n' || codepoint == '\r' || codepoint == '\t' || codepoint == 0x85 ||
            codepoint == 0x2028 || codepoint == 0x2029) {
            out += ' ';
        } else if (codepoint >= 0x20 && !(codepoint >= 0x7f && codepoint <= 0x9f)) {
            utf8proc_uint8_t encoded[4]{};
            const auto count = utf8proc_encode_char(codepoint, encoded);
            out.append(reinterpret_cast<const char*>(encoded), static_cast<std::size_t>(count));
        }
    }
    return out;
}

std::u32string codepoints(std::string_view value) {
    std::u32string out;
    for (std::size_t offset = 0; offset < value.size();) {
        utf8proc_int32_t codepoint = 0;
        offset += decode(value, offset, codepoint);
        out.push_back(static_cast<char32_t>(codepoint));
    }
    return out;
}

std::vector<std::size_t> boundaries(std::string_view value) {
    std::vector<std::size_t> out{0};
    utf8proc_int32_t state = 0;
    utf8proc_int32_t previous_codepoint = 0;
    for (std::size_t offset = 0; offset < value.size();) {
        utf8proc_int32_t codepoint = 0;
        const auto count = decode(value, offset, codepoint);
        if (offset != 0 &&
            utf8proc_grapheme_break_stateful(previous_codepoint, codepoint, &state)) {
            out.push_back(offset);
        }
        previous_codepoint = codepoint;
        offset += count;
    }
    if (!value.empty()) {
        out.push_back(value.size());
    }
    return out;
}

std::size_t previous(std::string_view value, std::size_t offset) {
    const auto positions = boundaries(value);
    const auto it = std::ranges::lower_bound(positions, offset);
    return it == positions.begin() ? 0 : *std::prev(it);
}

std::size_t next(std::string_view value, std::size_t offset) {
    const auto positions = boundaries(value);
    const auto it = std::ranges::upper_bound(positions, offset);
    return it == positions.end() ? value.size() : *it;
}

}  // namespace lazytmux::text
