// Accepted by the checker with 0 errors, but wrong: decltype lambda body.
//
// The body of a lambda inside decltype is never checked either.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

using L = decltype([](const int *p) -> int { return *p; });
int main() { const L l{}; return l(nullptr); }
