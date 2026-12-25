// Whether the rows of src/validator/rules/Library.lean are true, for the library that this is built with. tables.py
// starts it once for each row, with AddressSanitizer and the checks of the hardened library:
//
//   rows                       prints every row that is here
//   rows vector::size WORDS    calls it, and then does what the row says is fine. WORDS are those of library.txt
//   rows --empty vector::front calls it on an object without elements. The library has to stop that
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <source_location>
#include <span>
#include <stack>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace
{
  using View = std::string_view;

  // What the elements borrow from. It is never gone.
  const std::string OWNER = "the owner, which is too long to be kept inside of a string";

  // What the calls are given. It is gone soon after.
  struct Given
  {
    std::string text = "given, and also too long to be kept inside of a string";
    View view = text;
    int number = 7;
  };

  struct Says
  {
    std::string gives;
    bool looks = false;
    bool stores = false;
  };

  volatile size_t g_seen = 0;

  // Reads all of a value, so that AddressSanitizer notices if a part of it is gone.
  template<class T> void use(const T &x)
  {
    if constexpr (std::is_same_v<T, View> || std::is_same_v<T, std::string>)
      for (const char c : x)
        g_seen = g_seen + static_cast<unsigned char>(c);
    else if constexpr (std::is_same_v<T, const char *> || std::is_same_v<T, char *>)
      g_seen = g_seen + std::strlen(x);
    else if constexpr (std::is_arithmetic_v<T>)
      g_seen = g_seen + static_cast<size_t>(x);
    else if constexpr (std::is_pointer_v<T>)
      use(*x);
    else if constexpr (requires { x.first, x.second; })
    {
      use(x.first);
      use(x.second);
    }
    else if constexpr (requires { x.begin(); })
      for (const auto &item : x)
        use(item);
    else if constexpr (requires { static_cast<bool>(x) ? *x : *x; })
    {
      if (x)
        use(*x);
    }
    else if constexpr (requires { x.line(); })
      use(x.file_name());
    else
      static_assert(std::is_class_v<T> && std::is_empty_v<T>, "say how to read this");
  }

  [[noreturn]] void fail(const char *why)
  {
    std::fprintf(stderr, "WRONG: %s\n", why);
    std::exit(1);
  }

  struct Nothing
  {
  };

  // Makes an object, calls the function, and does all that the row allows.
  template<class Make, class Peek, class Call> void try_row(const Says &says, Make make, Peek peek, Call call)
  {
    using Object = decltype(make());
    using Result = decltype(call(std::declval<Object &>(), std::declval<Given &>()));
    auto object = std::make_unique<Object>(make());
    auto given = std::make_unique<Given>();
    const auto *inside = peek(*object);
    const auto finish = [&](const auto &result) {
      if (says.looks)
        use(*inside); // What was lent before is still there.
      if (says.gives == "self")
        use(result);
      if (!says.stores)
      {
        given.reset();
        use(*object);
        if (says.gives == "self")
          use(result);
      }
      if (says.gives == "nothing" && std::is_reference_v<Result>)
        fail("it gives a reference");
      if (says.gives != "self")
      {
        object.reset();
        if (!says.stores)
          use(result);
      }
    };
    if constexpr (std::is_void_v<Result>)
    {
      call(*object, *given);
      finish(Nothing{});
    }
    else
    {
      Result result = call(*object, *given);
      finish(result);
    }
  }

  struct Row
  {
    std::function<void(const Says &)> check;
    std::function<void()> on_empty;
  };

  std::map<std::string, Row> g_rows;

  auto peek_first(auto &x) -> const auto *
  {
    return std::addressof(*std::as_const(x).begin());
  }

  auto peek_value(auto &x) -> const auto *
  {
    return std::addressof(*std::as_const(x));
  }

  auto peek_itself(auto &x) -> const auto *
  {
    return std::addressof(x);
  }

  template<class T> auto empty() -> T &
  {
    static T nothing{};
    return nothing;
  }

#define CALL(...) [](auto &x, [[maybe_unused]] Given &g) -> decltype(auto) { return __VA_ARGS__; }
#define ROW(name, make, peek, ...)                                                                                     \
  g_rows[name] = {[](const Says &says) { try_row(says, make, [](auto &x) { return peek(x); }, CALL(__VA_ARGS__)); },   \
                  [] {                                                                                                 \
                    Given g;                                                                                           \
                    (void) CALL(__VA_ARGS__)(empty<decltype(make())>(), g);                                            \
                  }}

  auto text() -> std::string
  {
    return OWNER;
  }

  auto view() -> View
  {
    return OWNER;
  }

  auto span() -> std::span<const View>
  {
    static const std::vector<View> all = {OWNER, OWNER, OWNER};
    return all;
  }

  auto list() -> std::vector<View>
  {
    return {OWNER, OWNER, OWNER};
  }

  auto maybe() -> std::optional<View>
  {
    return OWNER;
  }

  auto place() -> std::source_location
  {
    return std::source_location::current();
  }

  auto unique() -> std::unique_ptr<std::string>
  {
    return std::make_unique<std::string>(OWNER);
  }

  auto shared() -> std::shared_ptr<std::string>
  {
    return std::make_shared<std::string>(OWNER);
  }

  void add_text()
  {
    ROW("basic_string::size", text, peek_first, x.size());
    ROW("basic_string::length", text, peek_first, x.length());
    ROW("basic_string::empty", text, peek_first, x.empty());
    ROW("basic_string::capacity", text, peek_first, x.capacity());
    ROW("basic_string::clear", text, peek_first, x.clear());
    ROW("basic_string::reserve", text, peek_first, x.reserve(1000));
    ROW("basic_string::push_back", text, peek_first, x.push_back(g.text[0]));
    ROW("basic_string::pop_back", text, peek_first, x.pop_back());
    ROW("basic_string::append", text, peek_first, (void) x.append(g.view));
    ROW("basic_string::assign", text, peek_first, (void) x.assign(g.view));
    ROW("basic_string::operator+=", text, peek_first, x += g.view);
    ROW("basic_string::resize", text, peek_first, x.resize(1000));
    ROW("basic_string::starts_with", text, peek_first, x.starts_with(g.view));
    ROW("basic_string::ends_with", text, peek_first, x.ends_with(g.view));
    ROW("basic_string::find", text, peek_first, x.find(g.view));
    ROW("basic_string::compare", text, peek_first, x.compare(g.view));
    ROW("basic_string::operator[]", text, peek_first, x[1]);
    ROW("basic_string::at", text, peek_first, x.at(1));
    ROW("basic_string::front", text, peek_first, x.front());
    ROW("basic_string::back", text, peek_first, x.back());
    ROW("basic_string::c_str", text, peek_first, x.c_str());
    ROW("basic_string::data", text, peek_first, x.data());
    ROW("basic_string::substr", text, peek_first, x.substr(1));
    ROW("basic_string::operator basic_string_view", text, peek_first, static_cast<View>(x));

    ROW("basic_string_view::size", view, peek_first, x.size());
    ROW("basic_string_view::length", view, peek_first, x.length());
    ROW("basic_string_view::empty", view, peek_first, x.empty());
    ROW("basic_string_view::starts_with", view, peek_first, x.starts_with(g.view));
    ROW("basic_string_view::ends_with", view, peek_first, x.ends_with(g.view));
    ROW("basic_string_view::find", view, peek_first, x.find(g.view));
    ROW("basic_string_view::compare", view, peek_first, x.compare(g.view));
    ROW("basic_string_view::substr", view, peek_first, x.substr(1));
    ROW("basic_string_view::operator[]", view, peek_first, x[1]);
    ROW("basic_string_view::at", view, peek_first, x.at(1));
    ROW("basic_string_view::front", view, peek_first, x.front());
    ROW("basic_string_view::back", view, peek_first, x.back());
    ROW("basic_string_view::data", view, peek_first, *x.data());
    ROW("basic_string_view::remove_prefix", view, peek_first, x.remove_prefix(1));
    ROW("basic_string_view::remove_suffix", view, peek_first, x.remove_suffix(1));
  }

  void add_lists()
  {
    ROW("span::size", span, peek_first, x.size());
    ROW("span::empty", span, peek_first, x.empty());
    ROW("span::subspan", span, peek_first, x.subspan(1));
    ROW("span::first", span, peek_first, x.first(1));
    ROW("span::last", span, peek_first, x.last(1));
    ROW("span::operator[]", span, peek_first, x[1]);
    ROW("span::front", span, peek_first, x.front());
    ROW("span::back", span, peek_first, x.back());
    ROW("span::data", span, peek_first, x.data());

    ROW("vector::size", list, peek_first, x.size());
    ROW("vector::empty", list, peek_first, x.empty());
    ROW("vector::capacity", list, peek_first, x.capacity());
    ROW("vector::clear", list, peek_first, x.clear());
    ROW("vector::reserve", list, peek_first, x.reserve(1000));
    ROW("vector::pop_back", list, peek_first, x.pop_back());
    ROW("vector::push_back", list, peek_first, x.push_back(g.view));
    ROW("vector::emplace_back", list, peek_first, x.emplace_back(g.view));
    ROW("vector::resize", list, peek_first, x.resize(1000, g.view));
    ROW("vector::assign", list, peek_first, x.assign(1000, g.view));
    ROW("vector::operator[]", list, peek_first, x[1]);
    ROW("vector::at", list, peek_first, x.at(1));
    ROW("vector::front", list, peek_first, x.front());
    ROW("vector::back", list, peek_first, x.back());
    ROW("vector::data", list, peek_first, x.data());
  }

  void add_single()
  {
    ROW("optional::has_value", maybe, peek_value, x.has_value());
    ROW("optional::operator bool", maybe, peek_value, static_cast<bool>(x));
    ROW("optional::reset", maybe, peek_value, x.reset());
    ROW("optional::value", maybe, peek_value, x.value());
    ROW("optional::operator*", maybe, peek_value, *x);
    ROW("optional::operator->", maybe, peek_value, x.operator->());
    // It gives what the object or the other value holds, so that one has to stay.
    ROW("optional::value_or", maybe, peek_value, x.value_or(OWNER));

    ROW("source_location::line", place, peek_itself, x.line());
    ROW("source_location::column", place, peek_itself, x.column());
    ROW("source_location::file_name", place, peek_itself, x.file_name());
    ROW("source_location::function_name", place, peek_itself, x.function_name());

    ROW("unique_ptr::operator bool", unique, peek_value, static_cast<bool>(x));
    ROW("unique_ptr::reset", unique, peek_value, x.reset());
    ROW("unique_ptr::operator*", unique, peek_value, *x);
    ROW("unique_ptr::operator->", unique, peek_value, x.operator->());
    ROW("shared_ptr::operator bool", shared, peek_value, static_cast<bool>(x));
    ROW("shared_ptr::reset", shared, peek_value, x.reset());
    ROW("shared_ptr::use_count", shared, peek_value, x.use_count());
    ROW("shared_ptr::operator*", shared, peek_value, *x);
    ROW("shared_ptr::operator->", shared, peek_value, x.operator->());
  }

  // The key of the element that is watched.
  auto first_key(const auto &x) -> View
  {
    if constexpr (requires { x.begin()->first; })
      return x.empty() ? View() : x.begin()->first;
    else
      return x.empty() ? View() : *x.begin();
  }

  // Every map and set for each row of "table". What insert and the like return holds an iterator, which the validator
  // follows by its type.
  template<class T> void add_table(const std::string &name)
  {
    static constexpr bool map = requires { typename T::mapped_type; };
    static constexpr auto make = []() -> T {
      if constexpr (map)
        return {{OWNER, OWNER}, {View(OWNER).substr(1), OWNER}};
      else
        return {OWNER, View(OWNER).substr(1)};
    };
    ROW(name + "::size", make, peek_first, x.size());
    ROW(name + "::empty", make, peek_first, x.empty());
    ROW(name + "::clear", make, peek_first, x.clear());
    ROW(name + "::contains", make, peek_first, x.contains(g.view));
    ROW(name + "::count", make, peek_first, x.count(g.view));
    ROW(name + "::erase", make, peek_first, x.erase(first_key(x)));
    if constexpr (requires(T t) { t.reserve(1000); })
      ROW(name + "::reserve", make, peek_first, x.reserve(1000));
    if constexpr (requires(T t) { t.at(OWNER); })
      ROW(name + "::at", make, peek_first, x.at(OWNER));
    if constexpr (map)
    {
      ROW(name + "::insert", make, peek_first, (void) x.insert({g.view, g.view}));
      ROW(name + "::emplace", make, peek_first, (void) x.emplace(g.view, g.view));
    }
    else
    {
      ROW(name + "::insert", make, peek_first, (void) x.insert(g.view));
      ROW(name + "::emplace", make, peek_first, (void) x.emplace(g.view));
    }
    if constexpr (requires(T t) { t.try_emplace(OWNER, OWNER); })
    {
      ROW(name + "::try_emplace", make, peek_first, (void) x.try_emplace(g.view, g.view));
      ROW(name + "::insert_or_assign", make, peek_first, (void) x.insert_or_assign(g.view, g.view));
      ROW(name + "::operator[]", make, peek_first, x[g.view]);
    }
  }

  // Outside the model, but the validator relies on the library to stop.
  void add_others()
  {
    using Queue = std::queue<int>;
    using Stack = std::stack<int>;
    using Deque = std::deque<int>;
    const auto add = [](const char *name, std::function<void()> on_empty) { g_rows[name] = {{}, std::move(on_empty)}; };
    add("deque::operator[]", [] { use(empty<Deque>()[1]); });
    add("deque::front", [] { use(empty<Deque>().front()); });
    add("deque::back", [] { use(empty<Deque>().back()); });
    add("deque::pop_front", [] { empty<Deque>().pop_front(); });
    add("deque::pop_back", [] { empty<Deque>().pop_back(); });
    add("queue::front", [] { use(empty<Queue>().front()); });
    add("queue::back", [] { use(empty<Queue>().back()); });
    add("queue::pop", [] { empty<Queue>().pop(); });
    add("stack::top", [] { use(empty<Stack>().top()); });
    add("stack::pop", [] { empty<Stack>().pop(); });
  }

  // Lists of names that say something a compiler can decide.
  static_assert(std::is_empty_v<std::allocator<int>> && std::is_empty_v<std::char_traits<char>> &&
                std::is_empty_v<std::default_delete<int>> && std::is_empty_v<std::less<int>> &&
                std::is_empty_v<std::hash<int>> && std::is_empty_v<std::equal_to<int>>); // defaultPolicy

  // An algorithm whose row does not say that it writes has to work on what cannot be changed.
  void only_look()
  {
    const std::vector<int> v = {1, 2, 3};
    const auto first = v.begin();
    const auto end = v.end();
    const auto two = [](const int &x) { return x == 2; };
    (void) std::find(first, end, 2), (void) std::count(first, end, 2), (void) std::ranges::contains(v, 2);
    (void) std::lower_bound(first, end, 2), (void) std::upper_bound(first, end, 2),
        (void) std::binary_search(first, end, 2);
    (void) std::min_element(first, end), (void) std::max_element(first, end), (void) std::adjacent_find(first, end);
    (void) std::distance(first, end), (void) std::find_if(first, end, two), (void) std::find_if_not(first, end, two);
    (void) std::count_if(first, end, two), (void) std::all_of(first, end, two), (void) std::any_of(first, end, two);
    (void) std::none_of(first, end, two);
  }

  // emptyAfterMove
  void moved_from()
  {
    auto s = text();
    auto l = list();
    auto u = unique();
    auto p = shared();
    const auto s2 = std::move(s);
    const auto l2 = std::move(l);
    const auto u2 = std::move(u);
    const auto p2 = std::move(p);
    if (!s.empty() || !l.empty() || u || p) // NOLINT: this is the question.
      fail("something is left after a move");
  }
} // namespace

int main(int argc, char **argv)
{
  add_text();
  add_lists();
  add_single();
  add_table<std::map<View, View>>("map");
  add_table<std::multimap<View, View>>("multimap");
  add_table<std::unordered_map<View, View>>("unordered_map");
  add_table<std::unordered_multimap<View, View>>("unordered_multimap");
  add_table<std::set<View>>("set");
  add_table<std::multiset<View>>("multiset");
  add_table<std::unordered_set<View>>("unordered_set");
  add_table<std::unordered_multiset<View>>("unordered_multiset");
  add_others();
  if (argc == 1)
  {
    only_look();
    moved_from();
    for (const auto &[name, row] : g_rows)
      std::puts(name.c_str());
    return 0;
  }
  const bool on_empty = std::strcmp(argv[1], "--empty") == 0;
  const auto row = argc == 3 ? g_rows.find(argv[on_empty ? 2 : 1]) : g_rows.end();
  if (row == g_rows.end())
    fail("there is no such row");
  if (on_empty)
    row->second.on_empty();
  else
  {
    const std::string words = argv[2];
    row->second.check({words.substr(0, words.find(' ')), words.find("looks") != std::string::npos,
                       words.find("stores") != std::string::npos});
  }
  return 0;
}
