// A proven loop: the integer square root, by binary search.
//
// Whole program tests could only sample the 4 billion inputs. The proof covers all of them, and that the loop
// always finishes. What the loop keeps true from round to round is stated in the proof, not here.
#include <auxid/validator.hpp>

#include <cstdint>

AU_PROFILE(strict);

namespace roots
{
  auto isqrt(uint32_t x) -> uint32_t
  {
    AU_PROVEN;
    AU_ENSURES(root, uint64_t{root} * root <= x);
    AU_ENSURES(root, (uint64_t{root} + 1) * (uint64_t{root} + 1) > x);

    uint64_t low = 0;
    uint64_t high = 65536;
    while (high - low > 1)
    {
      const uint64_t middle = low + (high - low) / 2;
      if (middle * middle <= x)
        low = middle;
      else
        high = middle;
    }
    return static_cast<uint32_t>(low);
  }
} // namespace roots
