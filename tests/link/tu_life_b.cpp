#include <auxid/validator.hpp>
AU_PROFILE(strict);
#include <string_view>
auto pick(std::string_view AU_IN(a) x, std::string_view AU_IN(b) y) -> std::string_view AU_IN(b) { return y; }
