// A copy that is changed, and that nobody reads. Most often, a `&` is missing.
#include <auxid/validator.hpp>
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

AU_PROFILE(strict);

struct Item
{
  std::string name;
  int count = 0;
  std::vector<int> prices;
};

auto one_element(std::vector<Item> &items) -> void
{
  auto item = items[0];
  item.count = 3; // expect: lost-change
}

auto every_element(std::vector<Item> &items) -> void
{
  for (auto item : items)
    item.prices.push_back(1); // expect: lost-change
}

auto every_number(std::vector<int> &numbers) -> void
{
  for (int n : numbers)
    n *= 2; // expect: lost-change
}

auto a_parameter(Item item) -> void
{
  item.prices[0] = 5; // expect: lost-change
  item.name.clear();
}

auto one_of_two(const std::array<Item, 2> &items) -> int
{
  Item first = items[0];
  Item second = items[1];
  first.count += 1; // expect: lost-change
  second.count += 1;
  return second.count;
}

auto inside_a_lambda(std::vector<Item> &items) -> void
{
  const auto reset = [](Item item) -> void {
    item.count = 0; // expect: lost-change
  };
  reset(items[0]);
}

auto both_parts(std::map<std::string, int> &prices) -> void
{
  for (auto [name, price] : prices)
    price *= 2; // expect: lost-change
}

auto fine_reference(std::vector<Item> &items) -> void
{
  Item &item = items[0];
  item.count = 3;
  for (Item &x : items)
    x.prices.clear();
}

auto fine_given_back(std::vector<Item> &items) -> void
{
  Item item = items[0];
  item.count = 3;
  items[0] = item;
}

auto fine_returned(Item item) -> Item
{
  item.count = 3;
  return item;
}

auto fine_moved_on(const std::vector<Item> &items) -> std::vector<Item>
{
  std::vector<Item> out;
  for (Item item : items)
  {
    item.count += 1;
    out.push_back(std::move(item));
  }
  return out;
}

auto fine_read_in_a_condition(std::string text) -> int
{
  text += "x";
  return text.empty() ? 0 : 1;
}

auto fine_counted_down(const std::vector<int> &numbers) -> int
{
  int left = numbers[0];
  int rounds = 0;
  while (left > 0)
  {
    left -= 2;
    ++rounds;
  }
  return rounds;
}

auto fine_captured(const std::vector<Item> &items) -> int
{
  Item item = items[0];
  const auto add = [&item]() -> void { item.count += 1; };
  add();
  return item.count;
}

// The number is on the heap, and others can see it.
auto fine_shared(std::shared_ptr<const std::vector<int>> all) -> int
{
  const std::shared_ptr<const std::vector<int>> mine = all;
  all.reset();
  return mine ? static_cast<int>(mine->size()) : 0;
}

class Machine
{
  int m_state = 0;

public:
  auto run() -> void
  {
    ++m_state;
  }
};

// What run() does is not looked at.
auto fine_unknown_call(Machine m) -> void
{
  m.run();
}
