#include <auxid/validator.hpp>
AU_PROFILE(strict);
auto twice(const int &x) -> int asm("_other");
auto main() -> int { return twice(2); }
