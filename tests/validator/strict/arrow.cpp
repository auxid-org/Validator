// `x->m` on classes with an operator-> of their own.
#include <auxid/validator.hpp>
AU_PROFILE(strict);
#include <memory>
#include <string>
#include <string_view>
#include <vector>

template <typename T> class Handle
{
  T m_value;

public:
  explicit Handle(T v) : m_value(std::move(v)) {}
  auto operator->() -> T * { return &m_value; }
  auto operator->() const -> const T * { return &m_value; }
};

template <typename T> class AU_TRUSTED("owns the value") Vouched
{
  T *m_value;

public:
  AU_TRUSTED("makes it") explicit Vouched(T v) : m_value(new T(std::move(v))) {}
  Vouched(const Vouched &) = delete;
  auto operator=(const Vouched &) -> Vouched & = delete;
  AU_TRUSTED("the only owner") ~Vouched() { delete m_value; }
  auto operator->() -> T * { AU_TRUSTED("never null") return m_value; }
};

class Null
{
public:
  auto operator->() const -> const std::string * { return nullptr; }
};

class Half
{
  std::string m_value;

public:
  auto operator->() const -> const std::string *
  {
    if (m_value.empty())
      return nullptr;
    AU_TRUSTED("not null here") return &m_value;
  }
};

class Leaky
{
  std::string m_value;

public:
  auto operator->() const -> std::string * { AU_TRUSTED("not true") return const_cast<std::string *>(&m_value); }
};

struct Twice
{
  Handle<std::string> inner{std::string("x")};
  auto operator->() -> Handle<std::string> & { return inner; }
};

auto accepted() -> std::size_t
{
  Handle<std::vector<int>> h{std::vector<int>()};
  h->push_back(1);
  const Handle<std::string> c{std::string("x")};
  Vouched<std::string> v{std::string("x")};
  v->clear();
  Twice t;
  t->clear();
  return h->size() + c->size() + v->size();
}

auto refused() -> void
{
  const Null n;
  static_cast<void>(n->size()); // expect: raw-pointer
  const Half h;
  static_cast<void>(h->size()); // expect: raw-pointer
  const Leaky l;
  l->clear(); // expect: raw-pointer
  const Handle<std::string> c{std::string("x")};
  static_cast<void>(c.operator->()->size()); // expect: raw-pointer
}

struct Pair
{
  std::string a;
  std::string b;
};

auto borrows() -> void
{
  Handle<std::vector<int>> h{std::vector<int>{1, 2}};
  const int &first = h->front();
  h->push_back(3);
  static_cast<void>(first == 1); // expect: invalidated-borrow
  const std::string &gone = Handle<Pair>(Pair())->a;
  static_cast<void>(gone.size()); // expect: dangling-borrow
  std::string text = "x";
  Vouched<std::string_view> view{std::string_view(text)};
  const std::string_view inside = view->substr(0);
  text.clear();
  static_cast<void>(inside.size()); // expect: invalidated-borrow
}
