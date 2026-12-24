// Accepted by the checker with 0 errors, but wrong: class operator new.
//
// make_unique uses S's own operator new, which is Strict and returns null.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

struct S { int n; S() : n(1) {} static auto operator new(std::size_t) -> void *AU_IN(static) { return nullptr; } static void operator delete(void *) {} };
int main() { const auto p = std::make_unique<S>(); return p->n; }
