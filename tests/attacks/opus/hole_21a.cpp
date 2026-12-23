// Accepted by the checker with 0 errors, but wrong: member used before its constructor.
//
// n is initialized first, by a method that uses s before s is constructed.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

struct S { int n; std::vector<int> s; S() : n(g()), s(3) {} auto g() -> int { s.push_back(1); return s[0]; } };
int main() { const auto p = std::make_unique<S>(); return p->n; }
