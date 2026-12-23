// Accepted by the checker with 0 errors, but wrong: builtin.
//
// A compiler builtin is declared at its first use, so when that is in a Strict file the builtin counts as Strict code.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

int main() { int x = 0; __builtin_free(&x); return x; }
