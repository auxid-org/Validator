#include <auxid/validator.hpp>
AU_PROFILE(strict);
auto never(int n) -> int
{
  AU_PROVEN;
  AU_REQUIRES(n > 0 && n < 0);
  AU_ENSURES(r, r == 42);
  return n / 0;
}
auto need(int n) -> int
{
  AU_PROVEN;
  AU_REQUIRES(n > 0);
  AU_ENSURES(r, r == 1);
  return n > 0 ? 1 : 2;
}
auto caller() -> int
{
  AU_PROVEN;
  AU_ENSURES(r, r == 2);
  return need(-5);
}
