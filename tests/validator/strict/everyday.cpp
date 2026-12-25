#include <auxid/validator.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// What ordinary programs do all the time.
AU_PROFILE(strict);

struct Person
{
  int id;
  std::string name;
};

enum class Kind
{
  Small,
  Large,
};

class Shape
{
  public:
  Shape(int sides, std::string name) : m_sides(sides), m_name(std::move(name))
  {
  }

  auto sides() const -> int
  {
    return m_sides;
  }

  auto name() const -> const std::string &
  {
    return m_name;
  }

  Kind kind = Kind::Small;
  double area = 0;

  private:
  int m_sides;
  std::string m_name;
};

namespace making
{
  struct Changes
  {
    int n;

    explicit Changes(int &from) : n(from)
    {
      from = 0;
    }
  };

  struct Views
  {
    std::size_t n;

    explicit Views(std::string_view text) : n(text.size())
    {
    }
  };

  struct FromShape
  {
    int n;

    FromShape(const Shape &s) : n(s.sides())
    {
    }
  };

  struct Wraps
  {
    FromShape inside;
    int n;

    Wraps(FromShape from, int m) : inside(from), n(m)
    {
    }
  };

  struct Careful
  {
    AU_NEEDS_TRUSTED("n is right") Careful(int n, int m) : sum(n + m)
    {
    }

    int sum;
  };

  struct Caller
  {
    int n = 0;

    template<typename F> Caller(F f, int m) : n(m)
    {
      f();
    }
  };

  struct Points
  {
    Points(const int *p, int m) : n(p ? m : 0)
    {
    }

    int n;
  };

  auto fine(std::vector<Person> &people, std::vector<Shape> &shapes, std::string name) -> std::unique_ptr<Shape>
  {
    people.emplace_back(1, "a");
    people.emplace_back(2, name).id = 3;
    shapes.emplace_back(4, "square");
    std::vector<std::pair<int, std::string>> pairs;
    pairs.emplace_back(1, "one");
    std::vector<std::string> texts;
    texts.emplace_back("one");
    texts.emplace_back(3, 'x');
    const auto shared = std::make_shared<Person>(3, "c");
    const auto views = std::make_unique<Views>(name);
    return std::make_unique<Shape>(static_cast<int>(views->n) + shared->id, std::move(name));
  }

  auto moved(std::string name) -> std::size_t
  {
    const auto p = std::make_unique<Person>(1, std::move(name));
    return name.size() + p->name.size(); // expect: use-after-move
  }

  auto moved_twice(std::vector<Person> &people, std::string name) -> void
  {
    people.emplace_back(1, std::move(name));
    people.emplace_back(2, name); // expect: use-after-move
  }

  auto stale(std::vector<Person> &people) -> int
  {
    const Person &first = people[0];
    people.emplace_back(1, "a");
    return first.id; // expect: invalidated-borrow
  }

  auto stale_result(std::vector<Person> &people) -> int
  {
    const Person &last = people.emplace_back(1, "a");
    people.clear();
    return last.id; // expect: invalidated-borrow
  }

  auto changes(int n) -> int
  {
    return std::make_unique<Changes>(n)->n; // expect: unsupported
  }

  auto converts(const Shape &s) -> int
  {
    return std::make_unique<Wraps>(s, 1)->n; // expect: unsupported
  }

  auto careful() -> int
  {
    return std::make_unique<Careful>(1, 2)->sum; // expect: needs-trusted
  }

  auto careful_in_vector(std::vector<Careful> &v) -> void
  {
    v.emplace_back(1, 2); // expect: needs-trusted
  }

  auto calls(int n) -> int
  {
    const auto f = [&n] { ++n; };
    return std::make_unique<Caller>(f, 1)->n + n; // expect: unsupported
  }

  auto points(const int &n) -> int
  {
    return std::make_unique<Points>(&n, 1)->n; // expect: raw-pointer
  }

  auto borrows(std::vector<std::string_view> &v) -> void
  {
    const std::string gone = "a";
    v.emplace_back(gone); // expect: unsupported
  }

  auto length(std::vector<std::string> &v, std::size_t n) -> void
  {
    v.emplace_back("abc", n); // expect: raw-pointer
  }
} // namespace making

namespace sorting
{
  auto fine(std::vector<Person> &people, std::vector<Shape> &shapes) -> void
  {
    std::sort(people.begin(), people.end(), [](const Person &a, const Person &b) -> bool { return a.id < b.id; });
    std::sort(people.begin(), people.end(), [](const Person &a, const Person &b) { return b.name < a.name; });
    std::stable_sort(people.begin(), people.end(),
                     [](const Person &a, const Person &b) { return a.name.size() > b.name.size(); });
    std::sort(people.begin(), people.end(),
              [](const Person &a, const Person &b) { return a.id != b.id ? a.id < b.id : a.name < b.name; });
    std::sort(people.begin(), people.end(),
              [](const Person &a, const Person &b) { return a.id < b.id || (a.id == b.id && a.name < b.name); });
    std::sort(people.begin(), people.end(),
              [](const Person &a, const Person &b) { return std::tie(a.id, a.name) < std::tie(b.id, b.name); });
    std::sort(people.begin(), people.end(), [](const Person &a, const Person &b) {
      if (a.name != b.name)
        return a.name < b.name;
      return a.id > b.id;
    });
    std::sort(shapes.begin(), shapes.end(), [](const Shape &a, const Shape &b) { return a.sides() < b.sides(); });
    std::sort(shapes.begin(), shapes.end(), [](const Shape &a, const Shape &b) { return a.name() < b.name(); });
    std::sort(shapes.begin(), shapes.end(), [](const Shape &a, const Shape &b) { return a.kind < b.kind; });
    std::vector<int> n{1, 2};
    std::sort(n.begin(), n.end(), [](int a, int b) { return a > b; });
  }

  auto largest(const std::vector<Shape> &v) -> double
  {
    const auto it =
        std::max_element(v.begin(), v.end(), [](const Shape &a, const Shape &b) { return a.area <= b.area; });
    return it != v.end() ? it->area : 0;
  }

  auto or_equal(std::vector<Person> &v) -> void
  {
    std::sort(v.begin(), v.end(), [](const Person &a, const Person &b) { return a.id <= b.id; }); // expect: unknown-library
  }

  auto always(std::vector<Person> &v) -> void
  {
    std::sort(v.begin(), v.end(), [](const Person &, const Person &) { return true; }); // expect: unknown-library
  }

  auto one_side(std::vector<Person> &v) -> void
  {
    std::sort(v.begin(), v.end(), [](const Person &a, const Person &b) { return a.id < 3 && b.id > 1; }); // expect: unknown-library
  }

  auto same_side(std::vector<Person> &v) -> void
  {
    std::sort(v.begin(), v.end(), [](const Person &a, const Person &) { return a.id < a.id; }); // expect: unknown-library // expect: likely-bug
  }

  struct Two
  {
    int x;
    int y;
  };

  auto crossed(std::vector<Two> &v) -> void
  {
    std::sort(v.begin(), v.end(), [](const Two &a, const Two &b) { return a.x < b.y; }); // expect: unknown-library
  }

  auto other_part(std::vector<Two> &v) -> void
  {
    std::sort(v.begin(), v.end(), // expect: unknown-library
              [](const Two &a, const Two &b) { return a.x != b.x ? a.y < b.y : a.x < b.x; });
    std::sort(v.begin(), v.end(), // expect: unknown-library
              [](const Two &a, const Two &b) { return a.x < b.x || (a.y == b.y && a.y < b.y); });
    std::sort(v.begin(), v.end(), // expect: unknown-library
              [](const Two &a, const Two &b) { return a.x < b.x || a.y < b.y; });
    std::sort(v.begin(), v.end(), [](const Two &a, const Two &b) { // expect: unknown-library
      if (a.x == b.x)
        return a.x < b.x;
      return a.y < b.y;
    });
    std::sort(v.begin(), v.end(), [](const Two &a, const Two &b) { // expect: unknown-library
      return std::tie(a.x, a.y) < std::tie(b.y, b.x);
    });
  }

  auto numbers(std::vector<Shape> &v) -> void
  {
    std::sort(v.begin(), v.end(), [](const Shape &a, const Shape &b) { return a.area < b.area; }); // expect: unknown-library
  }

  auto captured(std::vector<Two> &v, const std::vector<int> &rank) -> void
  {
    std::sort(v.begin(), v.end(), [&rank](const Two &a, const Two &b) { // expect: unknown-library
      return rank.at(static_cast<std::size_t>(a.x)) < rank.at(static_cast<std::size_t>(b.x));
    });
  }

  struct Counter
  {
    int n = 0;

    auto next() const -> int
    {
      return n % 2;
    }
  };

  auto random(std::vector<Counter> &v) -> void
  {
    std::sort(v.begin(), v.end(), [](const Counter &a, const Counter &b) { return a.next() < b.next(); }); // expect: unknown-library
  }

  struct Weird
  {
    int n = 0;

    friend auto operator<(const Weird &, const Weird &) -> bool
    {
      return true;
    }
  };

  struct HasWeird
  {
    Weird w;
  };

  auto weird(std::vector<HasWeird> &v) -> void
  {
    std::sort(v.begin(), v.end(), [](const HasWeird &a, const HasWeird &b) { return a.w < b.w; }); // expect: unknown-library
  }

  enum class Odd
  {
    A,
    B,
  };

  auto operator<(Odd, Odd) -> bool
  {
    return true;
  }

  struct HasOdd
  {
    Odd o;
  };

  auto odd(std::vector<HasOdd> &v) -> void
  {
    std::sort(v.begin(), v.end(), [](const HasOdd &a, const HasOdd &b) { return a.o < b.o; }); // expect: unknown-library
    std::sort(v.begin(), v.end(), // expect: unknown-library
              [](const HasOdd &a, const HasOdd &b) { return std::tie(a.o) < std::tie(b.o); });
  }

  struct Moves
  {
    int n = 0;

    Moves() = default;
    Moves(const Moves &) = default;
    auto operator=(const Moves &) -> Moves & = default;

    Moves(Moves &&other) noexcept : n(std::exchange(other.n, 0))
    {
    }

    auto operator=(Moves &&other) noexcept -> Moves &
    {
      n = std::exchange(other.n, 0);
      return *this;
    }
  };

  auto moves(std::vector<Moves> &v) -> void
  {
    std::sort(v.begin(), v.end(), [](const Moves &a, const Moves &b) { return a.n < b.n; }); // expect: unknown-library
  }

  auto stale(std::vector<Person> &v) -> int
  {
    const Person &first = v[0];
    std::sort(v.begin(), v.end(), [](const Person &a, const Person &b) { return a.id < b.id; });
    return first.id; // expect: invalidated-borrow
  }
} // namespace sorting

namespace numbers
{
  auto fine(int a, double x, std::vector<double> &v) -> double
  {
    const int n = std::abs(a) + std::clamp(a, 0, 10) + std::clamp(a, -3, -3);
    v[0] = std::clamp(v[1], 0.0, 1.0);
    return std::sqrt(x) + std::pow(x, 2.0) + std::floor(x) + sqrtf(1.0F) + std::fabs(x) + std::hypot(x, x) + n;
  }

  auto limits(int a, int low, int high) -> int
  {
    return std::clamp(a, low, high); // expect: unknown-library
  }

  auto turned(int a) -> int
  {
    return std::clamp(a, 10, 0); // expect: unknown-library
  }

  auto gone(int a) -> int
  {
    const int &n = std::clamp(a, 0, 10);
    return n; // expect: dangling-borrow
  }

  auto parts(double x) -> double
  {
    double whole = 0;
    return std::modf(x, &whole); // expect: unchecked-call
  }
} // namespace numbers

namespace elements
{
  auto fine(std::vector<int> &v, std::vector<std::string> &s, std::vector<std::vector<int>> &g) -> std::string
  {
    std::swap(v[0], v[1]);
    std::swap(v[0], v[0]);
    std::swap(s[0], s[1]);
    std::swap(g[0], g[1]);
    std::erase_if(v, [](int n) { return n == 0; });
    std::erase_if(s, [](const std::string &t) { return t.empty(); });
    const int limit = 3;
    std::erase_if(v, [&limit](int n) { return n > limit; });
    return std::format("{} {} {}", v[0], v[1], s[0]);
  }

  auto swapped(std::vector<std::vector<int>> &g) -> int
  {
    const int &n = g[0][0];
    std::swap(g[0], g[1]);
    return n; // expect: invalidated-borrow
  }

  auto grown(std::vector<int> &v) -> void
  {
    const auto grow = [&v]() -> int & {
      v.push_back(1);
      return v[0];
    };
    std::swap(v[0], grow()); // expect: invalidated-borrow
  }

  auto emptied(std::vector<std::unique_ptr<int>> &v, std::unique_ptr<int> p) -> int
  {
    if (!p)
      return 0;
    std::swap(p, v[0]);
    return *p; // expect: maybe-empty
  }

  auto erased(std::vector<int> &v) -> int
  {
    const int &first = v[0];
    std::erase_if(v, [](int n) { return n == 0; });
    return first; // expect: invalidated-borrow
  }

  auto looks(std::vector<int> &v) -> void
  {
    std::erase_if(v, [&v](int n) { return n == v[0]; }); // expect: conflicting-borrow
  }

  auto counts(std::vector<int> &v) -> int
  {
    int count = 0;
    std::erase_if(v, [&count](int n) { // expect: unknown-library
      ++count;
      return n == 0;
    });
    return count;
  }

  auto from_a_map(std::map<int, std::string> &m) -> void
  {
    std::erase_if(m, [](const std::pair<const int, std::string> &p) { return p.second.empty(); });
  }
} // namespace elements
