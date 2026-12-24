// Attacks that the checker refuses. Each namespace is one attack and must keep at least one error.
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

namespace lamstore_generic_lambda_pass
{
auto attack() -> int { std::string_view o = "a"; auto g = [](const auto &f, const std::string &s) { f(s); }; auto l = [&o](std::string_view s) { o = s; }; { std::string t = lng(); g(l, t); } return o[1]; }
} // namespace lamstore_generic_lambda_pass

namespace lamstore_direct_noarg
{
auto attack() -> int { std::string_view o = "a"; { std::string s = lng(); auto l = [&o, &s] { o = s; }; l(); } return o[1]; }
} // namespace lamstore_direct_noarg
