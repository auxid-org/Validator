// Attributes, pragmas and conditions that Strict accepts.
#pragma once
#include <auxid/validator.hpp>

#include <string_view>

AU_PROFILE(strict);

#pragma GCC diagnostic push
#pragma clang diagnostic ignored "-Wunused-parameter"
_Pragma("GCC diagnostic ignored \"-Wunused-variable\"")

#if defined(__auxid_validator__)
#  define AU_TEST_MARK [[clang::annotate("test")]]
#else
#  define AU_TEST_MARK
#endif

AU_TEST_MARK [[nodiscard]] [[gnu::always_inline]] inline auto one([[maybe_unused]] int unused) -> int
{
  return 1;
}

struct alignas(16) Wide final
{
#if !defined(_WIN32) // Clang ignores it there, which is an error.
  [[no_unique_address]]
#endif
  int x = 0;
};

constinit const int FIVE = 5;

[[deprecated("old")]] [[gnu::noinline, gnu::cold]] auto two(int n) -> int
{
  switch (n)
  {
  case 0:
    ++n;
    [[fallthrough]];
  case 1:
    return n;
  default:
    break;
  }
  if (n > 5) [[unlikely]]
    return 5;
  return n;
}

auto view(std::string_view text [[clang::lifetimebound]]) -> std::string_view
{
  return text;
}

AU_TRUSTED("trusted code may use any attribute")
[[gnu::pure]] auto trusted(int a) -> int
{
  return a;
}
#pragma GCC diagnostic pop

enum Old
{
  A,
  B,
  C,
};

enum Fixed : int
{
  D,
};

auto enums(int n) -> bool
{
  return static_cast<Old>(3) == C && static_cast<Fixed>(n) == D && static_cast<Old>(B) == A;
}

auto bad_enums(int n) -> bool
{
  return static_cast<Old>(4) == A   // expect: enum-range
         || static_cast<Old>(n) == A; // expect: enum-range
}
