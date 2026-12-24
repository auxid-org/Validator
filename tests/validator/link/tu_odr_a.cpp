#include <auxid/validator.hpp>
AU_PROFILE(strict);
struct Box { int a = 1; };
auto last(const Box &b) -> int;
auto main() -> int { const Box b; return last(b); }
