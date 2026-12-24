// Accepted by the checker with 0 errors, but wrong: copy constructor borrows source.
//
// M's copy constructor borrows from the object that it copies, and its signature says so. vector copies elements when
// it grows, and nobody looks at that signature.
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

struct AU_LIFETIME(a) M { std::string own; std::string_view AU_IN(a) v; explicit M(std::string_view AU_IN(a) x) : own(lng()), v(x) {} M(const M &AU_IN(a) o) : own(lng()), v(o.own) {} };
int main() { std::vector<M> r; M w("abc"); r.push_back(w); r.push_back(w); return r[0].v[1]; }
