// Accepted by the checker with 0 errors, but wrong: variable in its own initializer.
//
// x is read, and r copied, before either exists. ASan does not see it.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

int main() { int x = x; std::string r = r; return x; }
