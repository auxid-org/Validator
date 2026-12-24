#include <auxid/validator.hpp>
AU_PROFILE(strict);
auto get(int i) -> const int & AU_IN(static);
auto main() -> int { const int &r = get(3); return r; }
