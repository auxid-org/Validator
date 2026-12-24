// A block of a list that nested calls share. What they add is in the middle of it, so this is a warning.
#include <auxid/validator.hpp>

#include <cstddef>
#include <string>
#include <vector>

AU_PROFILE(strict);

struct Node
{
  std::size_t first = 0;
  std::size_t count = 0;
};

struct State
{
  std::string text;
  std::size_t at = 0;
  std::vector<std::size_t> args;
  std::vector<Node> nodes;
};

constexpr int MOST = 100;

auto more(State &state) -> bool
{
  if (state.at >= state.text.size() || state.text[state.at] == ')')
    return false;
  ++state.at;
  return true;
}

// ---- Mixed

auto mixed(State &state, int depth) -> std::size_t
{
  if (depth > MOST)
    return 0;
  const std::size_t start = state.args.size(); // expect: mixed-range
  std::size_t count = 0;
  while (more(state))
  {
    const std::size_t child = mixed(state, depth + 1);
    state.args.push_back(child);
    ++count;
  }
  state.nodes.push_back({start, count});
  return state.nodes.size();
}

auto through_another(State &state, int depth) -> std::size_t;

auto other(State &state, int depth) -> std::size_t
{
  return through_another(state, depth + 1);
}

auto through_another(State &state, int depth) -> std::size_t
{
  if (depth > MOST)
    return 0;
  const std::size_t start = state.args.size(); // expect: mixed-range
  for (int i = 0; i < 2; ++i)
    state.args.push_back(other(state, depth));
  state.nodes.push_back({start, 2});
  return state.nodes.size();
}

class Parser
{
  public:
  auto parse(int depth) -> std::size_t
  {
    if (depth > MOST)
      return 0;
    const auto start = m_args.size(); // expect: mixed-range
    for (int i = 0; i < 2; ++i)
      m_args.push_back(parse(depth + 1));
    m_nodes.push_back({start, 2});
    return m_nodes.size();
  }

  private:
  std::vector<std::size_t> m_args;
  std::vector<Node> m_nodes;
};

// ---- In one piece

// Collected first.
auto collected(State &state, int depth) -> std::size_t
{
  if (depth > MOST)
    return 0;
  std::vector<std::size_t> own;
  while (more(state))
    own.push_back(collected(state, depth + 1));
  const std::size_t start = state.args.size();
  for (const std::size_t x : own)
    state.args.push_back(x);
  state.nodes.push_back({start, own.size()});
  return state.nodes.size();
}

// Each call takes away what it added.
auto as_a_stack(State &state, int depth) -> std::size_t
{
  if (depth > MOST)
    return 0;
  const std::size_t start = state.args.size();
  while (more(state))
    state.args.push_back(as_a_stack(state, depth + 1));
  const std::size_t count = state.args.size() - start;
  state.args.resize(start);
  return count;
}

// Nothing is called that comes back here.
auto flat(State &state) -> std::size_t
{
  const std::size_t start = state.args.size();
  while (more(state))
    state.args.push_back(state.at);
  state.nodes.push_back({start, state.args.size() - start});
  return state.nodes.size();
}

// The list belongs to this call.
auto own_list(State &state, int depth) -> std::size_t
{
  if (depth > MOST)
    return 0;
  std::vector<std::size_t> own = {1};
  const std::size_t start = own.size();
  while (more(state))
    own.push_back(own_list(state, depth + 1));
  return own.size() - start;
}

// Only the number of the new node, and each call adds one after its children.
auto numbered(State &state, int depth) -> std::size_t
{
  if (depth > MOST)
    return 0;
  while (more(state))
    state.args.push_back(numbered(state, depth + 1));
  const std::size_t out = state.nodes.size();
  state.nodes.push_back({});
  return out;
}
