// Accepted by the checker with 0 errors, but wrong: lambda run by destructor.
//
// The same with no visible call: the destructor of a scope guard runs the lambda.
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

template<class F> struct Defer { F f; explicit Defer(F x) : f(std::move(x)) {} ~Defer() { f(); } };
int main() { std::string_view o = "a"; { std::string s = lng(); auto l = [&o, &s] { o = s; }; Defer<decltype(l)> d(std::move(l)); } return o[1]; }
