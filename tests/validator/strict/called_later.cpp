// AU_CALLED_LATER: a function that somebody calls who only sees the types of its parameters.
#include <auxid/validator.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

AU_PROFILE(strict);

template<typename Signature> class Callback;

template<typename R, typename... Args> class Callback<auto(Args...)->R>
{
  struct Base
  {
    virtual ~Base() = default;
    virtual auto call(Args... args) -> R = 0;
  };

  template<typename F> struct Holder final : Base
  {
    explicit Holder(F g) : f(std::move(g))
    {
    }

    auto call(Args... args) -> R override
    {
      AU_TRUSTED("the constructor checked what f does")
      {
        return f(static_cast<Args &&>(args)...);
      }
    }

    F f;
  };

  std::unique_ptr<Base> m_base;

  public:
  template<typename F>
  AU_TRUSTED("the mark checks f, and it holds no borrows that end")
  explicit Callback(AU_CALLED_LATER F AU_IN(static) f) : m_base(std::make_unique<Holder<F>>(std::move(f)))
  {
  }

  AU_TRUSTED("m_base is never empty") auto operator()(Args... args) -> R
  {
    return m_base->call(static_cast<Args &&>(args)...);
  }
};

auto twice(int x) -> int
{
  return x < 1000 ? 2 * x : 0;
}

auto fine(int start) -> int
{
  Callback<auto(int)->int> add(
      [start](int x) -> int { return start < 1000 && x < 1000 && x > 0 && start > 0 ? start + x : 0; });
  Callback<auto(int)->int> named(twice);
  Callback<auto(std::string_view)->void> keep(
      [all = std::vector<std::string>()](std::string_view s) mutable -> void { all.emplace_back(s); });
  Callback<auto(const std::string &)->int> size([](const std::string &s) -> int { return s.empty() ? 0 : 1; });
  keep("one");
  const int a = add(1);
  const int b = named(2);
  return a > b ? a : size("text");
}

auto captures(const std::string &name) -> void
{
  Callback<auto()->int> bad([&name]() -> int { return name.empty() ? 0 : 1; }); // expect: lifetime-mismatch
}

auto keeps() -> void
{
  auto keep = [all = std::vector<std::string_view>()](std::string_view s) mutable -> void { all.push_back(s); };
  Callback<auto(std::string_view)->void> bad(std::move(keep)); // expect: annotation-mismatch
}

auto borrows() -> void
{
  Callback<auto(const std::string &)->std::string_view> bad(
      [](const std::string &s) -> std::string_view { return s; }); // expect: annotation-mismatch
}

auto needs_more() -> void
{
  auto f = [](std::string_view AU_IN(static) s) -> int { return s.empty() ? 0 : 1; };
  Callback<auto(std::string_view)->int> bad(f); // expect: annotation-mismatch
}

auto generic() -> void
{
  auto f = [](const auto &x) -> int { return x.empty() ? 0 : 1; };
  Callback<auto(const std::string &)->int> bad(f); // expect: annotation-mismatch
}

struct Functor
{
  auto operator()(int x) const -> int
  {
    return x;
  }
};

auto object() -> void
{
  Callback<auto(int)->int> bad(Functor{}); // expect: annotation-mismatch
}

// The type of a function names what it takes, but holds nothing of it. A class that does hold it has to say so.
template<typename Signature> struct Keeper;

template<typename A> struct Keeper<auto(A)->void>
{
  A kept{}; // expect: missing-lifetime
};

auto hidden() -> bool
{
  Keeper<auto(std::string_view)->void> keeper;
  {
    const std::string s("text");
    keeper.kept = s;
  }
  return keeper.kept.empty();
}
