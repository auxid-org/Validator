// A list of views never holds a borrow of itself, whatever a lambda does with it. What its views look into still counts.
#include <auxid/validator.hpp>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

AU_PROFILE(strict);

auto fine_list(const std::string &s) -> std::size_t
{
  std::vector<std::string_view> list;
  const auto add = [&list](std::string_view w) { list.push_back(w); };
  add(s);
  add(s);
  return list.size();
}

auto fine_nested(const std::string &s) -> std::size_t
{
  std::vector<std::vector<std::string_view>> lists;
  const auto add = [&lists](std::string_view w) { lists.push_back({w}); };
  add(s);
  return lists.size();
}

auto fine_table(const std::string &s) -> std::size_t
{
  std::map<std::string_view, std::string_view> table;
  const auto add = [&table](std::string_view w) { table.emplace(w, w); };
  add(s);
  add(s);
  return table.size();
}

auto fine_last(const std::string &s) -> bool
{
  std::optional<std::string_view> last;
  const auto keep = [&last](std::string_view w) { last = w; };
  keep(s);
  keep(s);
  return last.has_value();
}

auto keeps_too_long() -> std::size_t
{
  std::vector<std::string_view> list;
  const auto add = [&list](std::string_view w) { list.push_back(w); };
  {
    const std::string s = "a text that is too long for the string itself";
    add(s);
  }
  return list[0].size(); // expect: dangling-borrow
}

// The view may look into the string next to it, and moves with it.
auto next_to_a_text() -> std::size_t
{
  std::vector<std::pair<std::string, std::string_view>> list;
  list.push_back({"short", ""});
  const auto link = [&list] {
    const std::string_view first = list[0].first;
    list[0].second = first;
  }; // expect: invalidated-borrow
  link();
  list.push_back({"other", ""});  // expect: conflicting-borrow
  return list[0].second.size();
}

// A lambda may only keep a borrow of another one's copy for as long as that one lives.
auto keeps_a_copy_of_another() -> std::size_t
{
  std::vector<std::string_view> list;
  const auto keep = [&list](std::string_view w) { list.push_back(w); };
  {
    const std::string s = "a text that is too long for the string itself";
    const auto outer = [s, &keep] { keep(s); };
    outer();
  }
  return list[0].size(); // expect: dangling-borrow
}

auto fine_keeps_a_copy_of_another() -> std::size_t
{
  const std::string s = "a text that is too long for the string itself";
  std::vector<std::string_view> list;
  const auto keep = [&list](std::string_view w) { list.push_back(w); };
  const auto outer = [s, &keep] { keep(s); };
  outer();
  return list[0].size();
}
