#include <auxid/validator.hpp>
AU_PROFILE(strict);
auto half(int n) -> int { AU_REQUIRES(n > 0 && n < 100); return n / 2; }
auto main() -> int { return half(-5) == -2 ? 0 : 1; }
