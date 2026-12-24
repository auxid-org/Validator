// Accepted by the checker with 0 errors, but wrong: unique ptr inside optional.
//
// It is also not reported when optional, pair or make_unique builds the unique_ptr.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

int main() { int x = 1; const std::optional<std::unique_ptr<int>> p(&x); return p.has_value(); }
