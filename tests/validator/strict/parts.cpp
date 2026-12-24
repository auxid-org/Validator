// Algorithms on a container that is a part of something, and so has no name. No iterator of it gets out.
#include <auxid/validator.hpp>

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

AU_PROFILE(strict);

struct Task
{
  std::string name;
  std::vector<std::size_t> needs;
  std::vector<std::string> tags;
};

auto has(const std::vector<Task> &tasks, std::size_t i, std::size_t x) -> bool
{
  return i < tasks.size() && std::ranges::binary_search(tasks[i].needs, x);
}

auto once(const std::vector<std::vector<int>> &all, std::size_t i, int x) -> bool
{
  return i < all.size() && std::ranges::count(all[i], x) == 1;
}

auto tagged(const std::vector<Task> &tasks, std::size_t i, const std::string &tag) -> bool
{
  return i < tasks.size() && std::ranges::count(tasks[i].tags, tag) + std::ranges::count(tasks[i].tags, "all") > 0;
}

auto each(const std::vector<Task> &tasks, std::size_t i) -> bool
{
  return i < tasks.size() &&
         std::ranges::all_of(
             tasks[i].needs, [&](std::size_t x) -> bool { return x < tasks.size(); }) &&
         std::ranges::none_of(tasks[i].tags, [](const std::string &t) -> bool { return t.empty(); });
}

auto changes_the_elements(std::vector<Task> &tasks) -> bool
{
  return std::ranges::all_of(tasks[0].tags, [](std::string &t) -> bool { // expect: unknown-library
    t.clear();
    return true;
  });
}

auto changes_what_it_captured(const std::vector<Task> &tasks, int n) -> bool
{
  return std::ranges::all_of(tasks[0].needs, [&](std::size_t) -> bool { return ++n > 0; }); // expect: unknown-library
}

auto from_a_pointer(const std::vector<Task> &tasks, AU_NULL_TERMINATED const char *tag) -> bool
{
  return std::ranges::count(tasks[0].tags, tag) > 0; // expect: unknown-library
}

auto position(const std::vector<Task> &tasks) -> bool
{
  return std::ranges::find(tasks[0].needs, 3) != tasks[0].needs.end(); // expect: unknown-library
}
