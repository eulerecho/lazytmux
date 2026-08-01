#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

/// @file
/// @brief UTF-8 text sanitizing and editing boundaries.

namespace lazytmux::text {

/// @brief Convert text to a printable single line without normalizing names.
/// @return Valid UTF-8; invalid bytes become replacement characters, line breaks
/// and tabs become spaces, and other C0/C1 controls are removed.
[[nodiscard]] std::string single_line(std::string_view value);

/// @brief Decode UTF-8, replacing each invalid byte with U+FFFD.
/// @return Unicode scalar values in input order.
[[nodiscard]] std::u32string codepoints(std::string_view value);

/// @brief Find extended grapheme boundaries using Unicode segmentation rules.
/// @return Byte offsets including zero and the end of the string.
/// @pre The input is valid UTF-8.
[[nodiscard]] std::vector<std::size_t> boundaries(std::string_view value);

/// @brief Find the grapheme boundary strictly before a byte offset, or zero.
/// @pre The input is valid UTF-8 and the offset does not exceed its size.
[[nodiscard]] std::size_t previous(std::string_view value, std::size_t offset);

/// @brief Find the grapheme boundary strictly after a byte offset, or the end.
/// @pre The input is valid UTF-8 and the offset does not exceed its size.
[[nodiscard]] std::size_t next(std::string_view value, std::size_t offset);

}  // namespace lazytmux::text
