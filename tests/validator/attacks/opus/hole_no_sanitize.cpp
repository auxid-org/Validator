#include <auxid/validator.hpp>
AU_PROFILE(strict);
#pragma clang attribute push(__attribute__((no_sanitize("address","undefined"))), apply_to = function)
auto add(int a, int b) -> int { return a + b; }
#pragma clang attribute pop
[[clang::no_sanitize("undefined")]] auto add2(int a, int b) -> int { return a + b; }
auto main() -> int { return add(2147483647, 1) == add2(2147483647, 1) ? 0 : 1; }
