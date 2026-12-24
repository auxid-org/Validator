// std::bit_cast may not make a value that its type cannot hold.
#include <auxid/validator.hpp>
#include <bit>

AU_PROFILE(strict);

enum Open
{
  A,
  B
};

enum Fixed : unsigned
{
  C
};

auto open(unsigned n) -> bool
{
  return std::bit_cast<Open>(n) == A; // expect: unknown-library
}

auto fixed(unsigned n) -> bool
{
  return std::bit_cast<Fixed>(n) == C && std::bit_cast<float>(n) > 1.0F;
}
