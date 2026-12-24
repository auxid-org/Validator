#include <auxid/validator.hpp>
import shapes;
AU_PROFILE(strict);

auto good(const int &x) -> const int &
{
  const int y = 2;
  return shapes::first(x, y);
}

auto bad(const int &x) -> const int &
{
  const int y = 2;
  return shapes::first(y, x); // expect: dangling-borrow
}
