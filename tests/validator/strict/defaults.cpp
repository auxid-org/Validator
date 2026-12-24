// Where a result borrows from if nobody wrote it: `Out &` can only come from `Out &`, not from a `const T &`.

#include <auxid/validator.hpp>

#include <string>
#include <string_view>
#include <vector>

AU_PROFILE(strict);

namespace
{
  struct Out
  {
    std::string text;
  };

  struct AU_LIFETIME(a) Holder
  {
    std::string &AU_IN(a) text;
  };

  auto operator<<(Out &out, const int &n) -> Out &
  {
    if (n > 0)
      out.text += "x";
    return out;
  }

  auto put(Out &out, const std::string &s) -> Out &
  {
    out.text += s;
    return out;
  }

  auto chain() -> std::size_t
  {
    Out out;
    out << 1 << 2 << 3;
    put(out, "a") << 4;
    const Out &same = put(out, std::string("a temporary"));
    return same.text.size();
  }

  auto pointed() -> std::size_t
  {
    Out out;
    Out &(*f)(Out &, const std::string &) = &put;
    return f(out, "a").text.size();
  }

  auto changed() -> std::size_t
  {
    Out out;
    Out &same = out << 1;
    out = Out();
    return same.text.size(); // expect: invalidated-borrow
  }

  auto returns_local(std::string &, const int &) -> std::string &
  {
    std::string b;
    return b; // expect: dangling-borrow
  }

  auto either(std::string &a, std::string &b) -> std::string & // expect: missing-lifetime
  {
    return a.empty() ? b : a;
  }

  auto held(std::string &a, const Holder &) -> std::string & // expect: missing-lifetime
  {
    return a;
  }

  auto read_only(std::string &, const std::string &b) -> const std::string & // expect: missing-lifetime
  {
    return b;
  }

  auto view(std::string &, const std::string &b) -> std::string_view // expect: missing-lifetime
  {
    return b;
  }

  auto element(std::vector<std::string_view> &v, const std::string &) -> std::string_view & // expect: missing-lifetime
  {
    return v[0];
  }
} // namespace

auto use_defaults() -> std::size_t
{
  return chain() + pointed() + changed();
}
