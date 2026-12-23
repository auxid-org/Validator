// Classes whose AU_INVARIANT holds whenever somebody else can look at them.
#include <auxid/validator.hpp>

#include <utility>
#include <vector>

AU_PROFILE(strict);

namespace
{
  class Range
  {
    int m_low = 0;
    int m_high = 0;

    AU_INVARIANT(m_low <= m_high);
    AU_INVARIANT(width() >= 0);

public:
    Range() = default;
    constexpr Range(int low, int high) : m_low(low), m_high(high < low ? low : high)
    {
      AU_REQUIRES(low > -1000 && low < 1000 && high < 1000);
    }

    explicit Range(int high) : Range(0, high)
    {
      AU_REQUIRES(high < 1000); // The other constructor runs before this.
    }

    auto width() const -> int { return m_high - m_low; }
    auto low() const -> int
    {
      return m_low;
    }

    // Breaks it for a moment, while it calls other public functions.
    auto move_to(int low) -> int
    {
      AU_REQUIRES(low > -1000 && low < 1000);
      AU_ENSURES(r, r == low);
      const int w = width();
      m_low = low + w + 1;
      nothing();
      m_low = low;
      m_high = low;
      set_high(low + w);
      return m_low;
    }

    auto set_high(int high) -> void { m_high = high < m_low ? m_low : high > 9000 ? 9000 : high; }
    auto nothing() -> void {}
    auto operator+=(int n) -> Range &
    {
      AU_REQUIRES(n >= 0 && n < 1000 && m_high < 5000);
      m_high += n;
      return *this;
    }

    // Two objects of one class at the same time.
    auto take(Range &other) -> void
    {
      if (other.width() > 0)
        other.move_to(other.low() + 1);
      m_high = m_low;
    }

    static auto make() -> Range { return Range(1, 2); }
  };

  template<typename T> class Stack
  {
    std::vector<T> m_items;
    std::size_t m_count = 0;
    AU_INVARIANT(m_items.size() == m_count);

public:
    auto push(T item) -> void
    {
      m_items.push_back(std::move(item));
      ++m_count;
    }

    // Leaves an object that nobody may look at.
    auto finish() && -> std::vector<T>
    {
      return std::move(m_items);
    }

    auto count() const -> std::size_t { return m_count; }
  };

  constexpr Range FIXED(1, 5);
} // namespace

AU_TRUSTED("the program") auto main() -> int
{
  Range a(5);
  Range b = Range::make();
  a.move_to(7);
  a += 3;
  b.take(a);
  Stack<int> s;
  s.push(1);
  const auto n = s.count();
  const auto items = std::move(s).finish();
  return a.low() == 8 && b.width() == 0 && FIXED.width() == 4 && items.size() == n ? 0 : 1;
}
