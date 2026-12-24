// Loops that compare.py runs in C++ and in Lean. All of them finish quickly, whatever the input.
#include <auxid/validator.hpp>

#include <cstdint>
#include <optional>

AU_PROFILE(strict);

namespace loops
{
  auto sum(uint8_t n) -> int32_t
  {
    AU_PROVEN;
    int32_t total = 0;
    for (int32_t i = 0; i < n; ++i)
      total += i;
    return total;
  }

  auto overflowing(int32_t x, uint8_t n) -> int32_t
  {
    AU_PROVEN;
    for (uint8_t i = 0; i < n; ++i)
      x += x;
    return x;
  }

  auto gcd(uint32_t a, uint32_t b) -> uint32_t
  {
    AU_PROVEN;
    while (b != 0)
    {
      const uint32_t r = a % b;
      a = b;
      b = r;
    }
    return a;
  }

  auto digits(uint64_t n) -> int32_t
  {
    AU_PROVEN;
    int32_t count = 0;
    do
    {
      ++count;
      n /= 10;
    } while (n != 0);
    return count;
  }

  auto skips(uint8_t n, uint8_t stop, uint8_t skip) -> int32_t
  {
    AU_PROVEN;
    int32_t total = 0;
    int32_t i = 0;
    for (; i < n; i += 3)
    {
      if (i == skip)
        continue;
      if (i > stop)
        break;
      total += 100 / (i - stop + 50);
    }
    return total * 1000 + i;
  }

  auto returns(uint8_t n, uint8_t wanted) -> std::optional<int32_t>
  {
    AU_PROVEN;
    for (int32_t i = 0; i < n; ++i)
    {
      const int32_t square = i * i;
      if (square % 251 == wanted)
        return i;
    }
    return std::nullopt;
  }

  auto forever(uint32_t x) -> uint32_t
  {
    AU_PROVEN;
    while (true)
    {
      if (x < 1000)
        return x;
      x = x / 3 + 1;
    }
  }

  auto nested(uint8_t a, uint8_t b) -> int32_t
  {
    AU_PROVEN;
    int32_t total = 0;
    for (int32_t i = 0, k = 40; i < k; ++i, --k)
    {
      int32_t row = 0;
      for (int32_t j = 0; j < (b & 15); ++j)
      {
        if (j == i)
          continue;
        if (i * j == a)
          return total - row;
        if (j > 12)
          break;
        row += j;
      }
      total += row;
    }
    return total;
  }

  auto switched(uint8_t a, uint8_t b) -> int32_t
  {
    AU_PROVEN;
    int32_t r = b;
    for (int32_t i = 0; i < 20; ++i)
    {
      switch ((a + i) % 5)
      {
      case 0:
        continue;
      case 1:
        r += 3;
        break;
      case 2:
        r = r * 2; // Falls through.
      case 3:
        r -= i;
        break;
      default:
        if (r > 5000)
          return -r;
      }
      if (r < -100)
        break;
    }
    return r;
  }

  // What follows the `if` is translated once per branch, but its loop only once.
  auto after_branch(bool down, uint8_t n) -> int32_t
  {
    AU_PROVEN;
    int32_t step = 2;
    if (down)
      step = -3;
    int32_t at = 100;
    do
    {
      at += step;
      if (at % 7 == 0)
        continue;
      ++at;
    } while (at > 0 && at < n);
    return at;
  }

  auto uses_loop(uint8_t n) -> int32_t
  {
    AU_PROVEN;
    int32_t best = 0;
    for (uint8_t i = 0; i < (n & 31); ++i)
      if (sum(i) % 17 > best)
        best = sum(i) % 17;
    return best;
  }

  auto collatz(uint8_t n) -> int32_t
  {
    AU_PROVEN;
    int32_t state = n; // The same name as the generated code uses.
    int32_t steps = 0;
    while (state > 1)
    {
      state = state % 2 == 0 ? state / 2 : 3 * state + 1;
      steps++;
    }
    return steps;
  }
} // namespace loops
