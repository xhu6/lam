module;
#include <cstdio>

export module lam.abort;

import std;

namespace lam::abort {
export [[noreturn]] inline void abort(
  std::string_view message, const std::source_location &location = std::source_location::current()) noexcept {
  std::fprintf(stderr, "PANIC: %.*s\n  at %s:%u in %s\n", static_cast<int>(message.size()), message.data(),
    location.file_name(), location.line(), location.function_name());

  std::abort();
}
} // namespace lam::abort
