// std::shared_ptr. Other owners may be using the object, so it can only be read.
#include <auxid/validator.hpp>
#include <memory>
#include <string>

AU_PROFILE(strict);

struct Node
{
  int value = 0;
  std::string name;
  std::shared_ptr<Node> next; // expect: recursion
};

struct Shape
{
  virtual ~Shape() = default;
};

struct Circle : Shape
{
};

struct Plain
{
};

struct Named : Plain
{
  std::string name;
};

auto sum(std::shared_ptr<Node> n) -> int
{
  int all = 0;
  while (n)
  {
    all += n->value;
    n = n->next; // The new one is copied before the old one goes.
  }
  return all;
}

auto shares() -> int
{
  const auto p = std::make_shared<int>(1);
  const auto q = p;
  return *p + *q;
}

auto becomes_base() -> std::shared_ptr<Shape>
{
  return std::make_shared<Circle>();
}

auto hidden_destructor() -> std::shared_ptr<Plain>
{
  return std::make_shared<Named>(); // expect: banned
}

auto writes() -> void
{
  auto p = std::make_shared<Node>();
  p->value = 1; // expect: mutable-from-shared
}

auto unchecked(const std::shared_ptr<Node> &p) -> int
{
  return p->value; // expect: maybe-empty
}

auto outlived() -> std::size_t
{
  auto p = std::make_shared<Node>();
  const std::string &name = p->name;
  p.reset();
  return name.size(); // expect: invalidated-borrow
}

auto replaced_by_its_child(Node n) -> void
{
  if (n.next)
    n = *n.next; // expect: conflicting-borrow
}

auto points_elsewhere(int &x) -> void
{
  const std::shared_ptr<int> p(std::make_shared<int>(1), &x); // expect: raw-pointer expect: unsupported
}
