// Accepted by the checker with 0 errors, but wrong: switch label in unreachable block.
//
// A case label inside a nested block that follows no reachable statement: the checker treats the whole block as
// unreachable and skips it silently, so nothing in it is checked.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

int main() { int k = 1; std::vector<int> v(1); const int &r = v[0]; switch (k) { { case 1: v.push_back(1); v.push_back(2); } } return r; }
