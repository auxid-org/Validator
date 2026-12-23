// Accepted by the checker with 0 errors, but wrong: library converts array.
//
// The same for an array that becomes a span.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

int main() { std::optional<std::span<const int>> p; { int a[3] = {1, 2, 3}; p = a; } return (*p)[1]; }
