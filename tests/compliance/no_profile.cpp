// Nothing here is annotated, and the file has no profile, so nothing is borrow checked. That must be said.
#include <string>
#include <string_view>
#include <vector>

struct Parser
{
  std::string_view src;    // not-checked
  const std::string &name; // not-checked
};

struct Plain
{
  int size;
  std::string text;
};

auto pick(const std::string &a, const std::string &b) -> const std::string & // not-checked
{
  return a.size() > b.size() ? a : b;
}

auto first(const std::vector<std::string> &v) -> std::string_view // Can only borrow from v.
{
  return v[0];
}
