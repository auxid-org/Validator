// Functions that take text and lists, where the validator has to make some up.
#include <auxid/validator.hpp>

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

AU_PROFILE(strict);

// As in Auxid.
namespace au
{
  class AU_LIFETIME(a) AU_TRUSTED("the text is there for as long as the view") StringView
  {
    const char *AU_IN(a) text;
    std::size_t length;

public:
    constexpr StringView(const char *AU_IN(a) t, std::size_t n) : text(t), length(n)
    {
    }

    constexpr auto size() const -> std::size_t
    {
      return length;
    }

    AU_TRUSTED("i is below the length") constexpr auto find(char c) const -> std::size_t
    {
      for (std::size_t i = 0; i < length; ++i)
        if (text[i] == c)
          return i;
      return length;
    }
  };
} // namespace au

namespace
{
  auto count_words(std::string_view text) -> std::size_t
  {
    AU_ENSURES(r, (r == 0) == (text.find_first_not_of(' ') == std::string_view::npos)); // wrong: because count_words("") returns 1
    std::size_t n = 1;
    for (const char c : text)
      n += c == ' ' ? 1U : 0U;
    return n;
  }

  auto first_part(au::StringView text) -> std::size_t
  {
    AU_ENSURES(r, r < text.size() || text.size() == 0); // wrong: because first_part("a") returns 1
    return text.find(':');
  }

  // The definition, however slow.
  auto is_largest(int x, std::span<const int> all) -> bool
  {
    bool found = false;
    for (const int other : all)
    {
      if (other > x)
        return false;
      found = found || other == x;
    }
    return found;
  }

  auto largest(std::span<const int> all) -> int
  {
    AU_REQUIRES(!all.empty());
    AU_ENSURES(r, is_largest(r, all)); // wrong: AU_ENSURES failed: is_largest(r, all), because largest({-1}) returns 0
    int most = 0;
    for (const int x : all)
      most = x > most ? x : most;
    return most;
  }

  auto without_sevens(std::vector<int> all) -> std::vector<int>
  {
    AU_ENSURES(r, r.size() == all.size()); // wrong: in without_sevens({7})
    std::vector<int> out;
    for (const int x : all)
      if (x != 7)
        out.push_back(x);
    return out;
  }

  auto without_comment(const std::string &line) -> std::string
  {
    AU_ENSURES(r, r.find('#') == std::string::npos); // wrong: in without_comment("##")
    return line.substr(0, line.rfind('#'));
  }

  // Nothing is wrong with these.
  auto sum(const std::vector<unsigned> &all) -> unsigned
  {
    AU_ENSURES(r, r == 0 || !all.empty());
    unsigned n = 0;
    for (const unsigned x : all)
      n += x;
    return n;
  }

  auto shout(const std::string &text) -> std::string
  {
    AU_ENSURES(r, r.size() == text.size() + 1);
    return text + "!";
  }

  class Names
  {
public:
    auto add(const std::string &name) -> void
    {
      m_all.push_back(name);
      if (name != "ab")
        ++m_count;
    }

private:
    std::vector<std::string> m_all;
    std::size_t m_count = 0;
    AU_INVARIANT(m_count == m_all.size()); // wrong: AU_INVARIANT failed: m_count == m_all.size(), in Names x; x.add("ab")
  };
} // namespace

AU_TRUSTED("the program") auto main() -> int
{
  Names names;
  names.add("a");
  const std::vector<int> some = {1, 2};
  return static_cast<int>(count_words("a") + first_part(au::StringView("a", 1)) + sum({}) + shout("").size() +
                          without_sevens(some).size() + without_comment("").size()) +
         largest(some);
}
