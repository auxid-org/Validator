// Accepted by the checker with 0 errors, but wrong: move child into parent.
//
// The source is owned by the target. Assigning `next` frees the source before `s` is taken from it.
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

struct N { std::unique_ptr<N> next; std::string s; N() : s(lng()) {} };
int main() { N n; n.next = std::make_unique<N>(); n = std::move(*n.next); return n.s[1]; }
