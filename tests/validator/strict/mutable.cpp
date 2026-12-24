// Classes with a reference that is not const. What it refers to counts as a part of the object.
#include <auxid/validator.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

AU_PROFILE(strict);

struct AU_LIFETIME(a) Writer
{
  explicit Writer(std::string &AU_IN(a) o) : out(o)
  {
  }

  auto add(std::string_view t) -> void
  {
    out += t;
  }

  auto view() const -> std::string_view
  {
    return out;
  }

  auto wrong() const -> void
  {
    out.clear(); // expect: mutable-from-shared
  }

  auto take() -> std::string
  {
    return std::move(out); // expect: move-from-borrow
  }

  std::string &AU_IN(a) out;
};

struct AU_LIFETIME(a) Views
{
  std::vector<std::string_view> &AU_IN(a) all; // expect: unsupported
};

// Right.
auto write() -> std::size_t
{
  std::string s = "a";
  Writer w(s);
  w.add("b");
  w.out += "c";
  Writer v = std::move(w);
  v.add("d");
  return s.size();
}

auto read(const Writer &w) -> std::size_t
{
  return w.out.size() + w.view().size();
}

// Wrong.
auto two_ways() -> std::size_t
{
  std::string s = "a";
  Writer v(s);
  Writer w(s);
  v.add("b"); // expect: invalidated-borrow
  return s.size();
}

auto copied(const Writer &w) -> void
{
  Writer v = w; // expect: copied-lambda
  v.add("b");
}

auto old_view() -> std::size_t
{
  std::string s = "a";
  const Writer w(s);
  const std::string_view v = w.view();
  s.clear();
  return v.size(); // expect: invalidated-borrow
}

auto many_copies(std::string &s) -> std::size_t
{
  const std::vector<Writer> v(2, Writer(s)); // expect: copied-lambda
  return v.size();
}
