#include <auxid/validator.hpp>
AU_PROFILE(strict);
#include "io.hpp"
auto first() -> int { return g_ref.r; }
auto main() -> int { return g_cached - 5; }
