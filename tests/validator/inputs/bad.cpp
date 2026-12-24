// Every line marked `// wrong: text` has an error with that text when the validator makes up the inputs, and no other line.
#include <auxid/validator.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

AU_PROFILE(strict);

namespace
{
  auto half(int x) -> int
  {
    AU_REQUIRES(x >= 0);
    AU_ENSURES(r, r * 2 == x); // wrong: AU_ENSURES failed: r * 2 == x, because half(1) returns 0
    return x / 2;
  }

  auto distance(int a, int b) -> int
  {
    AU_ENSURES(r, r >= 0);
    return a > b ? a - b : b - a; // wrong: outside the range of representable values
  }

  auto last_day(int month) -> int
  {
    AU_REQUIRES(month >= 1 && month <= 12);
    AU_ENSURES(r, r >= 28); // wrong: because last_day(11) returns 3
    if (month == 2)
      return 28;
    return month == 11 ? 3 : 31 - (month - 1) % 7 % 2;
  }

  enum class Color
  {
    RED,
    GREEN,
    BLUE = 7,
  };

  auto name_length(Color c) -> std::size_t
  {
    AU_ENSURES(r, r > 0); // wrong: because name_length(Color::BLUE) returns 0
    std::string s;
    switch (c)
    {
    case Color::RED: s = "red"; break;
    case Color::GREEN: s = "green"; break;
    case Color::BLUE: break;
    }
    return s.size();
  }

  auto divide(int a, int b) -> int
  {
    AU_REQUIRES(b != 0); // wrong: AU_REQUIRES failed: b != 0, in average(0, 0)
    AU_REQUIRES(b != -1);
    return a / b;
  }

  auto average(int sum, int count) -> int
  {
    AU_REQUIRES(count >= 0);
    return divide(sum, count);
  }

  auto asserts(unsigned x) -> unsigned
  {
    AU_REQUIRES(x < 100);
    const unsigned y = x / 3;
    AU_ASSERT(y < 33); // wrong: AU_ASSERT failed: y < 33, in asserts(99)
    return y;
  }

  // Only trusted code can get this wrong.
  auto freed(int x) -> int
  {
    AU_REQUIRES(x > 41);
    AU_TRUSTED("wrong on purpose")
    {
      int *p = new int(x);
      delete p;
      return *p; // wrong: deleted
    }
  }

  struct Range
  {
    int low;
    int high;
  };

  auto width(const Range &r) -> int
  {
    AU_REQUIRES(r.low <= r.high);
    AU_REQUIRES(r.low > -1000 && r.high < 1000);
    AU_ENSURES(w, w > 0); // wrong: AU_ENSURES failed: w > 0, because width({0, 0}) returns 0
    return r.high - r.low;
  }

  template<typename T> auto twice(T x) -> T
  {
    AU_REQUIRES(x < 100);
    AU_ENSURES(r, r > x || x == T{0}); // wrong: because twice(-1) returns -2
    return static_cast<T>(x + x);
  }

  auto too_far(unsigned n) -> std::size_t
  {
    AU_REQUIRES(n <= 4);
    std::vector<int> v(4);
    AU_TRUSTED("wrong on purpose")
    {
      return static_cast<std::size_t>(v.data()[n]); // wrong: past-the-end pointer, in too_far(4)
    }
  }

  auto checked(unsigned n) -> int
  {
    AU_REQUIRES(n <= 4);
    const std::vector<int> v(4);
    return v[n]; // wrong: this stops the program, in checked(4)
  }
} // namespace

AU_TRUSTED("the program") auto main() -> int
{
  twice<short>(3);
  return half(2) + distance(1, 2) + last_day(1) + static_cast<int>(name_length(Color::RED)) + average(1, 1) +
         static_cast<int>(asserts(1)) + freed(50) + width({1, 2}) + static_cast<int>(too_far(1)) + checked(1);
}
