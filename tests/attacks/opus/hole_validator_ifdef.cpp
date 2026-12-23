#include <auxid/validator.hpp>
AU_PROFILE(strict);
#include <string>
#include <string_view>
auto f() -> std::string_view AU_IN(static)
{
#if defined(__auxid_validator__)
  return "ok";
#else
  std::string s(100, 'x'); std::string_view v = s; return v;
#endif
}
auto main() -> int { return f()[0] == 'x' ? 0 : 1; }
