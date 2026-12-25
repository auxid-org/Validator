// A view that comes out of a function which also got a lambda. A lambda without captures has nothing it could look into.
#include <auxid/validator.hpp>
#include <string>
#include <string_view>

AU_PROFILE(strict);

template <typename F>
auto through(const std::string &AU_IN(a) s, F &&AU_IN(a) f) -> std::string_view AU_IN(a)
{
  return f(s);
}

template <typename F>
auto itself(F &&AU_IN(a) f) -> const F &AU_IN(a)
{
  return f;
}

template <typename F>
struct AU_LIFETIME(a) Holder
{
  const F &AU_IN(a) f;
};

template <typename F>
auto hold(const F &AU_IN(a) f) -> Holder<F> AU_IN(a)
{
  return Holder<F>{f};
}

auto fine_no_captures(const std::string &AU_IN(a) s) -> std::string_view AU_IN(a)
{
  return through(s, [](const std::string &x) -> std::string_view { return x; });
}

auto fine_called_at_once(const std::string &AU_IN(a) s) -> std::string_view AU_IN(a)
{
  return [](const std::string &x) -> std::string_view { return x; }(s);
}

auto looks_into_a_copy(const std::string &s) -> std::size_t
{
  const std::string t = "a text that is on the heap, for sure";
  const std::string_view v = through(s, [t](const std::string &) -> std::string_view { return t; });
  return v.size(); // expect: dangling-borrow
}

auto argument_is_gone() -> std::size_t
{
  std::string_view v;
  {
    const std::string s = "a text that is on the heap, for sure";
    v = through(s, [](const std::string &x) -> std::string_view { return x; });
  }
  return v.size(); // expect: dangling-borrow
}

auto the_lambda_itself() -> int
{
  const auto &f = itself([]() -> int { return 1; });
  return f(); // expect: dangling-borrow
}

auto something_that_holds_it() -> int
{
  const auto h = hold([]() -> int { return 1; });
  return h.f(); // expect: dangling-borrow
}

// What a lambda returns may come from what it captured, whatever the lifetimes of the function say that calls it.
auto captured_and_changed(const std::string &s) -> std::size_t
{
  std::string t = "a text that is on the heap, for sure";
  const auto one = [&t](const std::string &) -> std::string_view { return t; };
  const std::string_view v = through(s, one);
  t = "other";
  return v.size(); // expect: invalidated-borrow
}

class AU_LIFETIME(b) Other
{
  const std::string &AU_IN(b) m_text;

public:
  explicit Other(const std::string &AU_IN(b) text) : m_text(text) {}

  auto operator()(const std::string &) const -> std::string_view AU_IN(b)
  {
    return m_text;
  }
};

auto an_object_that_is_called(const std::string &s) -> std::size_t
{
  std::string t = "a text that is on the heap, for sure";
  const Other one(t);
  const std::string_view v = through(s, one);
  t = "other";
  return v.size(); // expect: invalidated-borrow
}

template <typename F>
auto by_value(F f) -> std::size_t
{
  return f().size();
}

auto fine_no_borrow_comes_back() -> std::size_t
{
  const std::string t = "text";
  return by_value([&t]() -> std::string_view { return t; });
}

auto fine_changed_after(const std::string &s) -> std::size_t
{
  std::string t = "text";
  const std::size_t n = through(s, [&t](const std::string &) -> std::string_view { return t; }).size();
  t = "other";
  return n;
}
