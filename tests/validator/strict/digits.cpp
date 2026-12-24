// A number that may have a sign, and is only checked for being below 0. "-0" gets through, so this is a warning.
#include <auxid/validator.hpp>

#include <optional>
#include <string_view>

AU_PROFILE(strict);

// As in Auxid.
namespace au
{
  template<class T> auto parse_int(std::string_view text, unsigned base = 10) -> std::optional<T>
  {
    return text.size() == base ? std::optional<T>(T{1}) : std::nullopt;
  }

  template<class T> auto parse_digits(std::string_view text) -> std::optional<T>
  {
    return text.starts_with("-") ? std::nullopt : parse_int<T>(text);
  }
} // namespace au

using au::parse_digits, au::parse_int;

// ---- "-0" gets through

auto below(std::string_view word) -> bool
{
  const auto n = parse_int<long>(word);
  return n && !(*n < 0); // expect: signed-digits
}

auto other_way(std::string_view word) -> bool
{
  const auto n = parse_int<long>(word.substr(1));
  if (!n || 0 > *n) // expect: signed-digits
    return false;
  return *n < 1000;
}

auto from_a_variable(std::string_view word) -> long
{
  const auto n = parse_int<int>(word);
  const long value = n.value_or(0);
  return value >= 0 ? value : 7; // expect: signed-digits
}

auto directly(std::string_view word) -> bool
{
  return parse_int<long>(word).value_or(0) > -1; // expect: signed-digits
}

auto maybe_a_word(const std::optional<std::string_view> &word) -> bool
{
  if (!word)
    return false;
  const auto n = parse_int<long>(*word);
  return n && *n >= 0; // expect: signed-digits
}

// ---- It does not, or nobody says that a sign is wrong

auto digits(std::string_view word) -> bool
{
  const auto n = parse_digits<long>(word);
  return n && *n >= 0;
}

auto no_sign(std::string_view word) -> bool
{
  const auto n = parse_int<unsigned>(word);
  return n && *n < 5;
}

auto from_one(std::string_view word) -> bool
{
  const auto n = parse_int<long>(word);
  return n && *n >= 1;
}

auto not_zero(std::string_view word) -> bool
{
  const auto n = parse_int<long>(word);
  return n && *n >= 0 && *n != 0;
}

auto any(std::string_view word) -> bool
{
  const auto n = parse_int<long>(word);
  return n && *n < 100;
}

auto looks(std::string_view word) -> bool
{
  const auto n = parse_int<long>(word);
  return !word.starts_with("-") && n && *n >= 0;
}

auto all_digits(std::string_view text) -> bool
{
  for (const char c : text)
    if (c < '0' || c > '9')
      return false;
  return true;
}

auto helper(std::string_view word) -> bool
{
  const auto n = parse_int<long>(word);
  return all_digits(word) && n && *n >= 0;
}

auto other_number(std::string_view word, int m) -> bool
{
  const auto n = parse_int<long>(word);
  return n && m >= 0;
}
