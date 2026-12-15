#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

// Text encodings found in on-disk structures
namespace utils {

// Appends the UTF-8 encoding of a Unicode code point
void append_utf8(std::string& out, uint32_t code_point);

// UTF-16LE (names in NTFS, long file names...) to UTF-8. Stops at the first
// NUL; unpaired surrogates become U+FFFD.
std::string utf16le_to_utf8(const uint8_t* data, size_t size_bytes);

} // namespace utils
