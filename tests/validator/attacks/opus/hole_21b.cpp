// Accepted by the checker with 0 errors, but wrong: member read before its constructor.
//
// The same with no method, only the order of two members.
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

struct S { char c; std::string s; S() : c(s[40]), s(lng()) {} };
int main() { const auto p = std::make_unique<S>(); return p->c; }
