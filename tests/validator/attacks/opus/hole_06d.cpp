// Accepted by the checker with 0 errors, but wrong: lambda calls captured lambda.
//
// The same without a template: a lambda calls another that it captured by reference.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);
auto lng() -> std::string { return "tttttttttttttttttttttttttttttttttttttttttttttttt"; }

int main() { std::string_view o = "a"; auto l = [&o](std::string_view s) { o = s; }; auto g = [&l] { std::string s = lng(); l(s); }; g(); return o[1]; }
