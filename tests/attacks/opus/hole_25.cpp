// Accepted by the checker with 0 errors, but wrong: no return at end.
//
// A function that returns a value may reach its end without returning one.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

auto f(const std::string &s) -> const std::string & { if (!s.empty()) return s; }
int main() { return f(std::string()).size(); }
