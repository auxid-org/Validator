// What the right side of an assignment does comes first, also if the operator is a function.
#include <auxid/validator.hpp>
#include <memory>
#include <string>
#include <utility>
#include <vector>

AU_PROFILE(strict);

auto grow(std::vector<std::string> &v) -> std::string
{
  v.push_back("x");
  return "y";
}

auto elements(std::vector<std::string> v) -> void
{
  v[0] += grow(v);
  v[0] = grow(v);
}

auto pointer(std::unique_ptr<int> p) -> int
{
  p = std::make_unique<int>(p ? *p : 0);
  return *p;
}

auto inside(std::vector<std::string> &v) -> void
{
  const std::string &r = v[0];
  v[1] = grow(v) + r; // expect: invalidated-borrow
}

auto pick(std::vector<std::string> &v) -> std::string &
{
  v.push_back("z");
  return v[0];
}

auto left_ends_right(std::vector<std::string> &v) -> void
{
  pick(v) = v[0]; // expect: invalidated-borrow
}

auto set(std::string &a, std::string b) -> void
{
  a = std::move(b);
}

auto arguments(std::vector<std::string> v) -> void
{
  set(v[0], grow(v)); // expect: unsequenced expect: invalidated-borrow
}

struct Links
{
  int next = 0;
  int size = 0;
};

auto link(int next, Links &all) -> void
{
  all.next = next;
}

auto change(Links &all) -> int
{
  all.next = 1;
  return 2;
}

// The call starts after all arguments are there, so giving the object to it changes nothing yet.
auto given_and_read(Links &all) -> void
{
  link(all.next, all);
  link(all.size, all);
}

auto changed_and_read(Links &all) -> int
{
  link(change(all), all);
  return change(all) ^ all.next; // expect: unsequenced
}

auto read_and_changed(Links &all) -> int
{
  return all.next ^ change(all); // expect: unsequenced
}

auto also_as_arguments(int a, int b) -> int
{
  return a ^ b;
}

auto both_change(Links &all) -> int
{
  return also_as_arguments(change(all), all.next); // expect: unsequenced
}
