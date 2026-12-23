#include <auxid/validator.hpp>
AU_PROFILE(strict);
#include <vector>
auto sum(const std::vector<int> &v) -> int { int t = 0; for (const int x : v) t += x; return t; }
auto top(const std::vector<int> &v) -> int { const int first = v[0]; const int &r = first; const auto k = [&] { return r; }; [[gnu::musttail]] return sum(v); }
auto main() -> int { return top({1, 2, 3}) - 6; }
