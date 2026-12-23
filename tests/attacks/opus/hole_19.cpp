// Accepted by the checker with 0 errors, but wrong: unnamed bit field.
//
// An unnamed bit-field has no initializer, but is counted as if it had, so later fields get the wrong one or none.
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

struct AU_LIFETIME(a) S { int x : 3; int : 3; std::string_view AU_IN(a) v; };
int main() { S s{1, lng()}; return s.v[1]; }
