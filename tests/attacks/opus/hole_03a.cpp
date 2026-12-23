// Accepted by the checker with 0 errors, but wrong: static field from local.
//
// Nothing checks that what goes into an AU_IN(static) field is static, when it is a local borrow.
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

struct H { std::string_view AU_IN(static) v; };
int main() { H h{lng()}; return h.v[1]; }
