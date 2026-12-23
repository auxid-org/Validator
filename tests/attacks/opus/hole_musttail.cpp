#include <auxid/validator.hpp>
AU_PROFILE(strict);
#include <array>
// Too big to inline away; its own frame lands where the caller's frame was.
[[gnu::noinline]] auto leaf(const std::array<int, 64> &x) -> int
{
  std::array<int, 64> mine{};
  for (int &m : mine) m = 7;
  int sum = 0;
  for (const int m : mine) sum += m;
  for (const int v : x) sum += v;
  return sum - 64 * 7;
}
[[gnu::noinline]] auto top(const std::array<int, 64> &x) -> int
{
  const std::array<int, 64> local = x;
  [[clang::musttail]] return leaf(local);
}
auto main() -> int
{
  std::array<int, 64> one{};
  for (int &o : one) o = 1;
  return top(one) == 64 ? 0 : 1; // 64 if the local were still alive
}
