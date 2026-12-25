// A class that owns more of its own type, directly or through a list. The validator once followed it without an end.
#include <auxid/validator.hpp>

#include <memory>
#include <vector>

AU_PROFILE(strict);

struct Node
{
  int value = 0;
  std::unique_ptr<Node> left;
  std::vector<Node> others;
};

struct Maker
{
  int made = 0;

  auto make() -> std::unique_ptr<Node>
  {
    ++made;
    return std::make_unique<Node>();
  }

  auto make_node() -> Node
  {
    ++made;
    return Node{};
  }
};

auto grow(Maker &m) -> std::unique_ptr<Node>
{
  auto root = std::make_unique<Node>();
  root->left = m.make();
  root->others.push_back(m.make_node());
  return root;
}
