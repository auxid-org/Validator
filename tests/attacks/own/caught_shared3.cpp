// std::shared_ptr: copies, borrows that outlive it, lambdas and lists.
#include <auxid/validator.hpp>
#include <memory>
#include <string>
#include <vector>
#include <optional>
#include <utility>
AU_PROFILE(strict);
using std::shared_ptr;
using std::string;

struct Node
{
  int v = 0;
  shared_ptr<Node> next;
  string s;
};

struct Own
{
  int v = 0;
  std::unique_ptr<Own> next;
};

struct Kid
{
  std::vector<Kid> kids;
  int v = 0;
};

auto t01(shared_ptr<Node> n) -> int
{
  int s = 0;
  while (n)
  {
    s += n->v;
    n = n->next;
  }
  return s;
}

auto t02(Node n) -> void
{
  if (n.next)
    n = *n.next;
}

auto t03(std::unique_ptr<Own> n) -> void
{
  if (n)
    n = std::move(n->next);
}

auto t04(shared_ptr<Node> n) -> std::size_t
{
  if (!n)
    return 0;
  const string &s = n->s;
  n = n->next;
  return s.size();
}

auto t05(shared_ptr<Node> n) -> int
{
  if (!n)
    return 0;
  n = n->next;
  return n->v;
}

auto t06(Kid k) -> void
{
  if (!k.kids.empty())
    k = k.kids[0];
}

auto t07(std::optional<shared_ptr<Node>> o) -> void
{
  if (o && *o)
    o = (*o)->next;
}

auto t08(std::pair<shared_ptr<Node>, int> p) -> void
{
  if (p.first)
    p.first = p.first->next;
}

auto t09(shared_ptr<Node> &n) -> void
{
  if (n)
    n = n->next;
}

auto t10(shared_ptr<Node> n) -> void
{
  n = n;
}

auto t11(std::vector<shared_ptr<Node>> v) -> void
{
  if (v[0])
    v[0] = v[0]->next;
}
