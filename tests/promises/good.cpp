// Every kind of function that --sanitize can change so that its AU_ENSURES is checked. All of them hold.
#include <auxid/validator.hpp>
#include <memory>
#include <string>
#include <vector>
AU_PROFILE(standard);
auto a(int x) -> int
{
  AU_REQUIRES(x > 0 && x < 1000);
  AU_ENSURES(r, r == x + 1);
  AU_ENSURES(r,
             r > 0);
  x += 1;
  if (x > 3)
    return x;
  for (;;)
    return x;
}
auto b(std::unique_ptr<int> p) -> std::unique_ptr<int> { AU_ENSURES(r, r != nullptr); return p; }
auto c(std::string s) -> std::string
{
  AU_ENSURES(r, r.size() == s.size());
  std::string t = std::move(s);
  return t;
}
auto c2(std::string s) -> std::string
{
  AU_ENSURES(r, r.size() == s.size());
  return s;
}
auto d(const std::vector<int> AU_IN(a) &w) noexcept(true) -> const int &AU_IN(a)
{
  AU_ENSURES(r, &r == &w[0]);
  return w[0];
}
struct Pt { int x, y; };
auto e(int q) -> const Pt { AU_ENSURES(r, r.x == q); return {q, 1}; }
template<typename T> auto f(T x) -> T
{
  AU_ENSURES(r, r >= x);
  const auto g = [](T y) { return y; };
  return g(x);
}
template<typename T> auto h(T x, T y) { AU_REQUIRES(x < 1000 && y > 0 && y < 1000); AU_ENSURES(r, r > x); return x + y; }
template<typename T> struct C
{
  T m = 1;
  auto get() const -> T;
  auto set(T v) & -> C & { AU_ENSURES(r, r.m == v); m = v; return *this; }
};
template<typename T> auto C<T>::get() const -> T { AU_ENSURES(r, r == m); return m; }
constexpr auto i(int x) -> int { AU_ENSURES(r, r == x); return x; }
static_assert(i(4) == 4);
auto main() -> int
{
  const std::vector<int> w{1};
  C<long> z;
  return a(1) + a(5) + *b(std::make_unique<int>(1)) + (int) c("abc").size() + (int) c2("abc").size() + d(w) + e(3).x + f(2) +
             (int) f(2.5) + (int) f(std::string("ab")).size() + h(1, 2) + (int) z.set(5).get() + i(1) == 0;
}
