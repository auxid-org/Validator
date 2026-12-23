// Accepted by the checker with 0 errors, but wrong: lambda in template stores local.
//
// The template passes a local to a lambda that came from the caller. The lambda keeps it. Neither side reports it.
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

template<class F> void g(const F &f) { std::string s = lng(); f(s); }
int main() { std::string_view o = "a"; auto l = [&o](std::string_view s) { o = s; }; g(l); return o[1]; }
