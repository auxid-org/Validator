#include <auxid/validator.hpp>
AU_PROFILE(strict);
#include "cl.hpp"
auto main() -> int { __attribute__((cleanup(legacy_wipe))) int x = 0; return x; }
