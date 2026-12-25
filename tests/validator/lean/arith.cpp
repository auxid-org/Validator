// Functions that cover what the Lean translation supports. tests/compare.py runs the C++ and the Lean on the
// same inputs. AU_PROVEN is here only to have them translated; nobody proves them.
#include <auxid/validator.hpp>

#include <cstdint>
#include <optional>

AU_PROFILE(strict);

namespace arith
{
  enum class Op : uint8_t
  {
    Add,
    Sub,
    Mul,
    Div,
    Neg,
  };

  struct Pair
  {
    int32_t a;
    uint8_t b;
  };

  auto add(int32_t a, int32_t b) -> int32_t
  {
    AU_PROVEN;
    return a + b;
  }

  auto sub_mul(int32_t a, int32_t b) -> int32_t
  {
    AU_PROVEN;
    return (a - b) * 3;
  }

  auto divide(int32_t a, int32_t b) -> int32_t
  {
    AU_PROVEN;
    return a / b + a % b;
  }

  auto divide_unsigned(uint32_t a, uint32_t b) -> uint32_t
  {
    AU_PROVEN;
    return a / b - a % b;
  }

  auto shifts(int32_t a, int32_t b) -> int32_t
  {
    AU_PROVEN;
    return (a << b) ^ (a >> b);
  }

  auto shifts_unsigned(uint32_t a, int32_t b) -> uint32_t
  {
    AU_PROVEN;
    return (a << b) | (a >> b);
  }

  // uint8_t is computed as int, then cut back.
  auto narrow(uint8_t a, uint8_t b) -> uint8_t
  {
    AU_PROVEN;
    uint8_t r = a + b;
    r -= 3;
    ++r;
    r *= b;
    r >>= 1;
    return static_cast<uint8_t>(~r);
  }

  auto narrow_signed(int8_t a, int8_t b) -> int8_t
  {
    AU_PROVEN;
    int8_t r = a;
    r += b;
    r--;
    return static_cast<int8_t>(-r);
  }

  auto casts(int32_t a, int64_t b) -> int64_t
  {
    AU_PROVEN;
    const auto x = static_cast<uint8_t>(b);
    const auto y = static_cast<uint64_t>(a);
    const auto z = static_cast<int16_t>(y);
    return static_cast<int64_t>(y >> 7) + x - z;
  }

  auto compare(int32_t a, uint32_t b) -> int32_t
  {
    AU_PROVEN;
    int32_t r = 0;
    if (a < static_cast<int32_t>(b))
      r += 1;
    if (static_cast<uint32_t>(a) < b)
      r += 2;
    if (a >= 0 && b != 0 && a % static_cast<int32_t>(b) == 0)
      r += 4;
    else if (a <= -5 || !(b > 7))
      r += 8;
    return a == 3 ? r : -r;
  }

  // Division is only reached when the left side allows it.
  auto guarded(int32_t a, int32_t b) -> bool
  {
    AU_PROVEN;
    return b != 0 && a / b > 1;
  }

  auto apply(Op op, int32_t a, int32_t b) -> int32_t
  {
    AU_PROVEN;
    int32_t r = 100;
    switch (op)
    {
    case Op::Add:
      r = a + b;
      break;
    case Op::Sub:
      r = a - b;
      break;
    case Op::Mul:
      r -= 1; // Falls through.
    case Op::Div:
      r += a / b;
      break;
    case Op::Neg:
      return -a;
    }
    return r + 1;
  }

  auto pairs(int32_t a, uint8_t b) -> int32_t
  {
    AU_PROVEN;
    Pair p{a, b};
    Pair q = p;
    q.b += 200;
    p.a = q.b;
    q = p;
    q.a -= 1;
    return p.a - q.a + p.b;
  }

  auto half(int32_t a) -> std::optional<int32_t>
  {
    AU_PROVEN;
    if (a % 2 != 0)
      return std::nullopt;
    return a / 2;
  }

  auto quarter(int32_t a) -> int32_t
  {
    AU_PROVEN;
    const std::optional<int32_t> h = half(a);
    if (!h.has_value())
      return -1;
    const auto q = half(*h);
    return q ? *q : -2;
  }

  auto bools(bool a, bool b) -> int32_t
  {
    AU_PROVEN;
    const bool c = a != b;
    return c + (a && !b) * 2 + (a | b) * 4;
  }
} // namespace arith
