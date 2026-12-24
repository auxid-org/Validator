// A thread_local is gone when its thread ends, so it is not valid for the whole program.
#include <auxid/validator.hpp>
#include <span>

AU_PROFILE(strict);

thread_local const int T[3] = {1, 2, 3};
constexpr int C[3] = {1, 2, 3};

struct Holder
{
  static thread_local const int K;
};

thread_local const int Holder::K = 4;

auto as_span() -> std::span<const int> AU_IN(static)
{
  return std::span<const int>(T); // expect: dangling-borrow
}

auto element() -> const int &AU_IN(static)
{
  return T[1]; // expect: dangling-borrow
}

auto member() -> const int *AU_IN(static)
{
  return &Holder::K; // expect: dangling-borrow
}

auto constant() -> const int &AU_IN(static)
{
  return C[1];
}

auto inside() -> int
{
  const std::span<const int> s(T);
  return s[0] + Holder::K;
}
