// Accepted by the checker with 0 errors, but wrong: custom allocator.
//
// vector follows the raw pointer that a Strict allocator returns.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);

template<class T> struct A { using value_type = T; auto allocate(std::size_t) -> T *AU_IN(static) { return nullptr; } void deallocate(T *, std::size_t) {} };
int main() { const std::vector<int, A<int>> v(3); return v[0]; }
