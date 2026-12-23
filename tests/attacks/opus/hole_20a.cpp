// Accepted by the checker with 0 errors, but wrong: uninitialized member.
//
// A constructor may leave a member without a value.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

struct S { bool b; S() {} };
int main() { const auto p = std::make_unique<S>(); return p->b ? 1 : 0; }
