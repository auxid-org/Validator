// A result with nothing to borrow from can only be valid for the whole program. The body has to show it.
#include <auxid/validator.hpp>

#include <string>
#include <string_view>
#include <vector>

AU_PROFILE(strict);

enum class Code
{
  Empty,
  TooLong,
};

auto text_of(Code c) -> std::string_view
{
  switch (c)
  {
  case Code::Empty:
    return "it is empty";
  case Code::TooLong:
    return "it is too long";
  }
  return "?";
}

auto kept() -> std::size_t
{
  std::string_view v;
  {
    const Code c = Code::Empty;
    v = text_of(c);
  }
  return v.size();
}

auto of_a_local(Code c) -> std::string_view
{
  const std::string s(c == Code::Empty ? "a" : "b");
  return s; // expect: dangling-borrow
}

auto from_trusted_code(int n) -> std::string_view
{
  AU_TRUSTED("a test") // expect: missing-lifetime
  {
    return std::string_view("abc", static_cast<std::size_t>(n));
  }
}

auto says_so(int n) -> std::string_view AU_IN(static)
{
  AU_TRUSTED("a test")
  {
    return std::string_view("abc", static_cast<std::size_t>(n));
  }
}

// A text does not come from a number, so this can only be a part of `line`.
auto next_word(std::string_view line, std::size_t &pos) -> std::string_view
{
  const std::size_t from = pos;
  pos = line.find(' ', from);
  return line.substr(from < line.size() ? from : 0, 2);
}

auto word_of_a_local() -> std::string_view
{
  const std::string s = "a b";
  std::size_t pos = 0;
  return next_word(s, pos); // expect: dangling-borrow
}

auto either(std::string_view a, std::string_view b, int &n) -> std::string_view // expect: missing-lifetime
{
  return n++ == 0 ? a : b;
}

// Reading a text next to something that can change does not copy what can change it.
class AU_LIFETIME(a) Reader
{
public:
  Reader(std::string_view AU_IN(a) text, std::vector<int> &AU_IN(a) out) : m_text(text), m_out(out)
  {
  }

  auto known() -> bool
  {
    const std::string_view name = m_text.substr(0, 1);
    m_out.push_back(1);
    return is_known(name) || is_known(name);
  }

private:
  static auto is_known(std::string_view s) -> bool
  {
    return s == "a";
  }

  std::string_view AU_IN(a) m_text;
  std::vector<int> &AU_IN(a) m_out;
};
