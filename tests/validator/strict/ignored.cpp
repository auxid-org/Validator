// Results that must not be dropped in silence.
#include <auxid/validator.hpp>

#include <algorithm>
#include <vector>

AU_PROFILE(strict);

namespace
{
  struct [[nodiscard]] Failure
  {
    int code = 0;
  };

  struct [[nodiscard("it says whether the key is new")]] Told
  {
    bool ok = false;
  };

  class Opened
  {
public:
    [[nodiscard]] explicit Opened(int n) : m_n(n)
    {
    }

private:
    int m_n;
  };

  auto save() -> Failure
  {
    return {1};
  }

  auto plain() -> int
  {
    return 1;
  }

  [[nodiscard("the old value stays")]] auto insert(int n) -> bool
  {
    return n > 0;
  }

  template<typename T> auto twice(const T &x) -> void
  {
    insert(x); // expect: ignored-result
  }

  auto test(int n) -> void
  {
    save();   // expect: ignored-result
    (save()); // expect: ignored-result
    plain();
    insert(n);                               // expect: ignored-result
    n > 0 ? insert(1) : insert(2);           // expect: ignored-result
    save(), plain();                         // expect: ignored-result
    if (n > 1)
      insert(n);                             // expect: ignored-result
    for (int i = 0; i < 3; ++i, insert(i)) // expect: ignored-result
      save();                                // expect: ignored-result
    Opened(2); // expect: ignored-result
    const auto keep = [] { return save(); };
    keep(); // expect: ignored-result
    twice(n);

    static_cast<void>(save());
    (void)insert(n);
    const Failure kept = save();
    static_cast<void>(kept);
    if (insert(n))
      plain();
    static_cast<void>(Told{});
  }
} // namespace

auto main() -> int
{
  test(1);
  return 0;
}

// Both standard libraries, also where one of them does not say [[nodiscard]].
auto only_moved(std::vector<int> &v) -> void
{
  std::remove(v.begin(), v.end(), 1);                               // expect: ignored-result
  std::remove_if(v.begin(), v.end(), [](int x) { return x == 2; }); // expect: ignored-result
  v.erase(std::unique(v.begin(), v.end()), v.end());
}
