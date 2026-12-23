// A format string is a view of its text, and holds no borrow of what is printed with it.

#include <auxid/validator.hpp>
#include <format>
#include <string>
#include <vector>

AU_PROFILE(strict);

AU_TRUSTED("only reads the arguments, before it returns") auto print(std::string_view text) -> void
{
  static_cast<void>(text);
}

template<typename... Args>
AU_TRUSTED("reads the arguments before it returns")
auto log(std::format_string<Args...> text, Args &&...args) -> void
{
  print(std::format(text, std::forward<Args>(args)...));
}

auto fine(const std::string &name, int n) -> void
{
  log("plain");
  log("{} {}", "text", 1);
  log("{} is {}", name, n);
  n = 2;
  log("{}", n + 1);
}

auto still_borrows(std::vector<std::string> &v) -> void
{
  const std::string &first = v[0];
  v.clear();
  log("{}", first); // expect: invalidated-borrow
}

auto gone() -> void
{
  const std::string *p = nullptr;
  {
    const std::string s = "x";
    p = &s;
  }
  log("{}", p == nullptr); // expect: dangling-borrow
}

// fmt can also make one while the program runs, from text that may be gone later.
namespace fmt
{
  template<typename... T> struct AU_TRUSTED("a view of the text") fstring
  {
    std::string_view str;

    AU_TRUSTED("runs while compiling, on a constant") consteval fstring(const char *s) : str(s)
    {
    }

    AU_TRUSTED("a view of the text") explicit fstring(const std::string &s, int) : str(s)
    {
    }
  };
} // namespace fmt

AU_TRUSTED("a view of the text") auto runtime(const std::string &s) -> fmt::fstring<int &>
{
  return fmt::fstring<int &>(s, 0);
}

AU_TRUSTED("only reads it, before it returns") auto show(fmt::fstring<int &> text) -> void
{
  static_cast<void>(text);
}

auto made_at_run_time() -> void
{
  fmt::fstring<int &> text = "a constant";
  show(text);
  {
    const std::string s = "x";
    text = runtime(s);
    show(text);
  }
  show(text); // expect: dangling-borrow
}
