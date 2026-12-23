// Accepted by the checker with 0 errors, but wrong: static parameter from local.
//
// The same for a call: a local passed to an AU_IN(static) parameter that is then stored in an AU_IN(static) field.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);
auto lng() -> std::string { return "tttttttttttttttttttttttttttttttttttttttttttttttt"; }

struct H { std::string_view AU_IN(static) v; explicit H(std::string_view AU_IN(static) x) : v(x) {} };
int main() { H h(lng()); return h.v[1]; }
