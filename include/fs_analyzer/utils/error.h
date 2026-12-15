#pragma once

#include <iostream>
#include <string>

namespace utils {

// Stores `message` in `error` when the caller asked for it. With `log_tag`
// it is also printed to stderr as "[tag] message".
inline void set_error(std::string* error, const std::string& message, const char* log_tag = nullptr) {
    if (error) *error = message;
    if (log_tag) std::cerr << "[" << log_tag << "] " << message << std::endl;
}

} // namespace utils
