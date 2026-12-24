#include <auxid/validator.hpp>
AU_PROFILE(strict);
enum Old { A = 0, B = 1 };
auto main() -> int { Old o = static_cast<Old>(77); return o == A ? 0 : 1; }
