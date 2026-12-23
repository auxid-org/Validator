#include <auxid/validator.hpp>
AU_PROFILE(strict);
#include <array>
struct Box { std::array<int, 64> a{}; };
auto last(const Box &b) -> int { return b.a[63]; }
