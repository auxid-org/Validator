// Accepted by the checker with 0 errors, but wrong: global lambda body.
//
// The body of a lambda in a constant initializer (global, static member, static local) is never checked at all.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

const auto g_l = [](const std::vector<int> &w) -> const int & { std::vector<int> v(1); return v[0]; };
int main() { const std::vector<int> w; return g_l(w); }
