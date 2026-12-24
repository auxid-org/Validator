// The same for member functions, whose objects are made with public constructors and public calls.
#include <auxid/validator.hpp>

#include <cstddef>
#include <vector>

AU_PROFILE(strict);

namespace
{
  class Stack
  {
    std::vector<int> m_items;
    std::size_t m_count = 0;
    AU_INVARIANT(m_count == m_items.size()); // wrong: failed: m_count == m_items.size(), in Stack x; x.push(0); x.clear()

public:
    auto push(int item) -> void
    {
      m_items.push_back(item);
      ++m_count;
    }

    auto clear() -> void
    {
      m_items.clear();
    }

    auto top() const -> int
    {
      AU_REQUIRES(m_count != 0);
      AU_ENSURES(r, r >= 0 || m_count > 2); // wrong: in Stack x; x.push(-1); x.top(), which returns -1
      return m_items[m_count - 1];
    }

    // Needs an element, but does not say so.
    auto twice_top() const -> int
    {
      AU_ENSURES(r, r % 2 == 0);
      return m_items[0] / 2 * 2; // wrong: this stops the program, in Stack x; x.twice_top()
    }
  };

  class Range
  {
    int m_low;
    int m_high;
    AU_INVARIANT(m_low <= m_high); // wrong: failed: m_low <= m_high, in Range x(1, 0)

public:
    Range(int low, int high) : m_low(low), m_high(high) {}

    auto low() const -> int
    {
      return m_low;
    }
  };

  class Counter
  {
    int m_value;

public:
    explicit Counter(int start) : m_value(start)
    {
      AU_REQUIRES(start >= 0 && start < 100);
    }

    auto add(int n) -> int
    {
      AU_REQUIRES(n >= 0 && n < 100);
      AU_ENSURES(r, r == m_value && r < 150); // wrong: r == m_value && r < 150, in Counter x(
      m_value += n;
      return m_value;
    }

    // Says something about its object, which is not what the parameter was called with.
    auto operator+=(const int &n) -> Counter &
    {
      AU_REQUIRES(n > 0 && n < 100);
      AU_ENSURES(r, &r == this && m_value != 7); // wrong: m_value != 7, in Counter x(
      m_value += n;
      return *this;
    }
  };

  class Text
  {
    const char *AU_IN(static) m_data;
    std::size_t m_size = 0;

public:
    explicit Text(AU_NULL_TERMINATED const char *AU_IN(static) data) : m_data(data)
    {
      AU_TRUSTED("the text ends with a null character")
      {
        while (data[m_size] != 0)
          ++m_size;
      }
    }

    // Nothing says in code what this needs, so it is not used to make a Text.
    AU_NEEDS_TRUSTED("data has size characters") Text(const char *AU_IN(static) data, std::size_t size)
        : m_data(data), m_size(size)
    {
    }

    AU_NEEDS_TRUSTED("i is below size()") AU_TRUSTED("the caller promises it") auto get(std::size_t i) const -> char
    {
      AU_REQUIRES(i < m_size);
      AU_ENSURES(r, r != 'b'); // wrong: in Text x("abc"); x.get(1), which returns 98
      return m_data[i];
    }

    AU_TRUSTED("wrong on purpose") auto last() const -> char
    {
      AU_ENSURES(r, r != '?');
      return m_data[m_size - 1]; // wrong: in Text x(""); x.last()
    }
  };

  template<typename T> struct Pair
  {
    T a;
    T b;

    auto larger() const -> T
    {
      AU_ENSURES(r, r >= a && r >= b); // wrong: x.larger(), which returns 0
      return a;
    }
  };
} // namespace

AU_TRUSTED("the program") auto main() -> int
{
  Stack s;
  s.push(1);
  const Text t("abc");
  Counter c(1);
  c += 5;
  return s.top() + s.twice_top() + Range(1, 2).low() + c.add(1) + Pair<int>{1, 2}.larger() + t.last();
}
