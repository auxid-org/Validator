// Accepted by the checker with 0 errors, but wrong: virtual call while constructing.
//
// During B's constructor the object is only a B, so this calls a pure virtual function.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

struct B { int n; B() : n(0) { n = g(); } virtual ~B() = default; auto g() const -> int { return f(); } virtual auto f() const -> int = 0; };
struct D : B { auto f() const -> int override { return 1; } };
int main() { const D d; return d.n; }
