// What the code tells the compiler, and not the checker.
#include <auxid/validator.hpp>
AU_PROFILE(strict);

#pragma STDC FP_CONTRACT ON
#pragma GCC optimize("fast-math")
_Pragma("clang optimize off") auto one() -> int { return 1; }
_Pragma("clang optimize on")
#pragma clang fp reassociate(on)
#pragma omp parallel for

#define VALIDATOR __auxid_validator__

#ifndef __auxid_validator__
auto only_the_compiler() -> int { return 1; }
#elif 1
#  define NOT_OURS 1
#endif

[[gnu::optimize("fast-math")]] auto two() -> int { return 2; }
[[unknown::thing]] auto three() -> int { return 3; }
[[gnu::pure]] auto only_declared() -> int;
[[gnu::weak]] auto replaced() -> int { return 4; }
typedef int Low __attribute__((aligned(1)));
struct [[clang::trivial_abi]] Moved
{
  int x;
};
auto loop(int n) -> int
{
  [[gnu::section("__DATA,other")]] static const int five = 5;
#pragma clang loop vectorize(assume_safety)
  for (int i = 0; i < n; ++i)
    n -= i;
  return n + five;
}
auto by_type(int __attribute__((address_space(1))) *p) -> bool { return p == nullptr; }
