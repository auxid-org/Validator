// Accepted by the checker with 0 errors, but wrong: uninitialized aggregate.
//
// So may `S s;`, although `int x;` is an error. ASan cannot see it: reading s.a is reading an indeterminate value.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

struct S { int a; int b; };
int main() { S s; return s.a; }
