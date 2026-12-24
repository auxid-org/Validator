// Accepted by the checker with 0 errors, but wrong: lambda in template stores parameter.
//
// The same with a second parameter of the template: the caller does not learn that o now borrows from t.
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

template<class F> void g(const F &f, const std::string &s) { f(s); }
int main() { std::string_view o = "a"; auto l = [&o](std::string_view s) { o = s; }; { std::string t = lng(); g(l, t); } return o[1]; }
