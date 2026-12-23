// Accepted by the checker with 0 errors, but wrong: noreturn returns.
//
// Attributes that promise something are not checked: [[noreturn]] here, and [[assume(x)]] in the same way.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

[[noreturn]] void f() {}
int main() { f(); return 0; }
