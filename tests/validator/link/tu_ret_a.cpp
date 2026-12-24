#include <auxid/validator.hpp>
AU_PROFILE(strict);
auto number() -> const int & AU_IN(static);
auto main() -> int { const int &r = number(); return r; }
