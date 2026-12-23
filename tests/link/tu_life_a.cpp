#include <auxid/validator.hpp>
AU_PROFILE(strict);
#include <string>
#include <string_view>
auto pick(std::string_view AU_IN(a) x, std::string_view AU_IN(b) y) -> std::string_view AU_IN(a);
auto main() -> int
{
  std::string keep(100, 'k');
  std::string_view v;
  { std::string gone(100, 'g'); v = pick(keep, gone); }
  return v[0] == 'g' ? 1 : 0;
}
