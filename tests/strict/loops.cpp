// Loops. The first half is correct and must be accepted. The second half must be refused.
#include <auxid/validator.hpp>

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

AU_PROFILE(strict);

namespace loops
{
  auto count(const std::vector<int> &v) -> int
  {
    int n = 0;
    for (size_t i = 0; i < v.size(); ++i)
    {
      const int &x = v[i];
      if (x < 0)
        continue;
      if (x == 7)
        break;
      n += x;
    }
    return n;
  }

  // Each round's borrow is over before the next change.
  auto change_then_borrow(std::vector<int> &v) -> int
  {
    int sum = 0;
    while (sum < 100)
    {
      v.push_back(sum);
      const int &last = v.back();
      sum += last + 1;
    }
    return sum;
  }

  // The view is always renewed before the next use, so the change in between is harmless.
  auto renewed(std::string &s) -> char
  {
    std::string_view v = s;
    char last = 'a';
    for (int i = 0; i < 3; ++i)
    {
      last = v[0];
      s.push_back(last);
      v = s;
    }
    return v[0];
  }

  auto renewed_through_a_local(std::string &s) -> char
  {
    std::string_view v = s;
    for (int i = 0; i < 3; ++i)
    {
      const char c = v[0];
      s.push_back(c);
      const std::string_view fresh = s;
      v = fresh;
    }
    return v[0];
  }

  auto renewed_in_one_branch(std::string &s, bool grow) -> char
  {
    std::string_view v = s;
    if (grow)
    {
      s.push_back('x');
      v = s;
    }
    return v[0];
  }

  auto change_all(std::vector<int> &v) -> void
  {
    for (int &x : v)
      x += 1;
    for (auto &x : v)
      ++x;
  }

  auto copy_strings(const std::vector<std::string> &all) -> std::string
  {
    std::string out;
    for (const std::string &s : all)
      out += s;
    for (const std::string s : all) // NOLINT: a copy, on purpose.
      out += s;
    for (const std::string_view s : all)
      out += s;
    for (const char c : out)
      if (c == ' ')
        return out;
    return out;
  }

  auto longest(const std::vector<std::string> &all) -> std::string_view
  {
    std::string_view best = "";
    for (const auto &s : all)
      if (s.size() > best.size())
        best = s;
    return best;
  }

  auto find(const std::vector<int> &all, int wanted) -> const int *
  {
    for (const int &x : all)
      if (x == wanted)
        return &x;
    return nullptr;
  }

  // The loop never looks at the vector again after the change.
  auto change_then_leave(std::vector<int> &v) -> void
  {
    for (const int x : v)
      if (x == 1)
      {
        v.clear();
        break;
      }
  }

  auto trim(std::string_view s) -> std::string_view
  {
    while (!s.empty() && s[0] == ' ')
      s.remove_prefix(1);
    return s;
  }

  // Iterators into a view are copies, so the view may change.
  auto view_changes(std::string_view s) -> int
  {
    int n = 0;
    for (const char c : s)
    {
      n += c;
      s = "other";
    }
    return n;
  }

  auto until_done(std::vector<int> &v) -> int
  {
    int rounds = 0;
    do
    {
      if (v.empty())
        return rounds;
      if (v.back() == 3)
        continue;
      v.pop_back();
      ++rounds;
    } while (rounds < 10);
    return rounds;
  }

  auto once(std::string s) -> int
  {
    int n = 0;
    do
    {
      const std::string t = std::move(s);
      n = static_cast<int>(t.size());
    } while (false);
    return n;
  }

  auto forever(std::vector<int> &v) -> int
  {
    for (;;)
    {
      if (v.empty())
        return 1;
      v.pop_back();
    }
  }

  auto nested(const std::vector<std::vector<int>> &rows) -> int
  {
    int sum = 0;
    for (const auto &row : rows)
      for (const int x : row)
      {
        switch (x)
        {
        case 0:
          continue;
        case 1:
          break;
        default:
          sum += x;
        }
        ++sum;
      }
    return sum;
  }

  auto moved_and_refilled(std::vector<std::string> &out) -> void
  {
    std::string s = "a";
    for (int i = 0; i < 3; ++i)
    {
      out.push_back(std::move(s));
      s = "b";
    }
  }

  auto deep() -> int
  {
    int n = 0;
    for (int a = 0; a < 2; ++a)
      for (int b = 0; b < 2; ++b)
        for (int c = 0; c < 2; ++c)
          for (int d = 0; d < 2; ++d)
            for (int e = 0; e < 2; ++e)
              for (int f = 0; f < 2; ++f)
                n += a + b + c + d + e + f;
    return n;
  }

  // ---- Refused from here on

  auto push_while_iterating(std::vector<int> &v) -> void
  {
    for (const int x : v) // expect: invalidated-borrow
      v.push_back(x);
  }

  auto clear_while_changing(std::vector<int> &v) -> void
  {
    for (int &x : v) // expect: invalidated-borrow
    {
      x = 1;
      v.clear();
    }
  }

  auto read_while_changing(std::vector<int> &v) -> void
  {
    for (int &x : v) // expect: invalidated-borrow
      x = v[0];
  }

  auto element_after_change(std::vector<int> &v) -> void
  {
    for (int &x : v)
    {
      v.clear();
      x = 1; // expect: invalidated-borrow
      break;
    }
  }

  // Only wrong in the second round.
  auto second_round(std::vector<int> &v) -> int
  {
    int sum = 0;
    const int &first = v[0];
    for (int i = 0; i < 3; ++i)
    {
      sum += first; // expect: invalidated-borrow
      v.push_back(i);
    }
    return sum;
  }

  auto third_round(std::string &s) -> char
  {
    std::string_view a = "static";
    std::string_view b = "static";
    char last = 'a';
    for (int i = 0; i < 4; ++i)
    {
      last = b[0]; // expect: invalidated-borrow
      b = a;
      a = s;
      s.push_back('x');
    }
    return last;
  }

  // The borrow is made anew every round, but `kept` still holds the first one.
  auto same_borrow_earlier_round() -> int
  {
    std::optional<std::string_view> kept;
    std::string s = "text";
    int sum = 0;
    for (int i = 0; i < 3; ++i)
    {
      s.push_back('x');
      const std::string_view now = s;
      if (i == 0)
        kept = now;
      if (kept.has_value()) // expect: invalidated-borrow
        sum += (*kept)[0];
    }
    return sum;
  }

  auto collected_earlier_rounds(std::string &s) -> char
  {
    std::vector<std::string_view> all;
    for (int i = 0; i < 3; ++i)
    {
      s.push_back('x');
      all.push_back(s); // expect: invalidated-borrow
    }
    return all[0][0]; // Each borrow is reported only once.
  }

  auto body_local_escapes() -> char
  {
    std::string_view v = "static";
    for (int i = 0; i < 3; ++i)
    {
      const std::string s = "inner";
      v = s;
    }
    return v[0]; // expect: dangling-borrow
  }

  auto body_local_seen_next_round() -> int
  {
    std::string_view v = "static";
    int n = 0;
    while (n < 100)
    {
      n += v[0]; // expect: dangling-borrow
      const std::string s = "inner";
      v = s;
    }
    return n;
  }

  auto break_with_local() -> char
  {
    std::string_view v = "static";
    while (true)
    {
      const std::string s = "inner";
      v = s;
      if (v.size() > 2)
        break;
    }
    return v[0]; // expect: dangling-borrow
  }

  auto continue_with_local() -> int
  {
    std::string_view v = "static";
    int n = 0;
    for (int i = 0; i < 3; n += v[0]) // expect: dangling-borrow
    {
      ++i;
      const std::string s = "inner";
      v = s;
      if (i == 1)
        continue;
      v = "static";
    }
    return n;
  }

  auto do_condition_sees_dead_local() -> int
  {
    std::string_view v = "static";
    do
    {
      const std::string s = "inner";
      v = s;
    } while (v[0] == 'x'); // expect: dangling-borrow
    return 0;
  }

  auto loop_variable_copy() -> char
  {
    const std::vector<std::string> all{"a", "b"};
    std::string_view v = "static";
    for (const std::string s : all)
      v = s;
    return v[0]; // expect: dangling-borrow
  }

  auto moved_twice(std::vector<std::string> &out) -> void
  {
    std::string s = "a";
    for (int i = 0; i < 3; ++i)
      out.push_back(std::move(s)); // expect: use-after-move
  }

  auto moved_unless_first(std::vector<std::string> &out) -> void
  {
    std::string s = "a";
    for (int i = 0; i < 3; ++i)
    {
      if (i > 0)
        out.push_back(s); // expect: use-after-move
      const std::string t = std::move(s); // expect: use-after-move
    }
  }

  auto range_from_dead_temporary() -> int
  {
    int n = 0;
    for (const char c : std::string_view(std::string("temporary"))) // expect: dangling-borrow
      n += c;
    return n;
  }

  auto inner_changes_outer(std::vector<std::vector<int>> &rows) -> int
  {
    int n = 0;
    for (const auto &row : rows) // expect: invalidated-borrow
      for (const int x : row)
      {
        n += x;
        rows.clear();
      }
    return n;
  }

  auto range_of_const_view(std::span<const int> s) -> void
  {
    for (const int &x : s)
    {
      const int y = x;
      static_cast<void>(y);
    }
  }

  auto element_of_views_dies() -> char
  {
    std::vector<std::string_view> all;
    std::string_view last = "static";
    {
      const std::string s = "inner";
      all.push_back(s);
      for (const std::string_view v : all)
        last = v;
    }
    return last[0]; // expect: dangling-borrow
  }

  auto stored_through_element() -> char
  {
    std::vector<std::string_view> all{"a", "b"};
    {
      const std::string s = "inner";
      for (std::string_view &v : all)
        v = s;
    }
    return all[0][0]; // expect: dangling-borrow
  }

  auto wrong_lifetime(const std::vector<std::string> &AU_IN(a) all, std::string_view AU_IN(b) other)
      -> std::string_view AU_IN(b)
  {
    for (const auto &s : all)
      if (s.size() > other.size())
        return s; // expect: lifetime-mismatch
    return other;
  }

  auto stored_in_parameter(std::string_view &AU_IN(out) out) -> void // The slots, not the reference, matter.
  {
    for (int i = 0; i < 2; ++i)
    {
      const std::string s = "inner";
      out = s;
    }
  } // expect: dangling-borrow

  auto switch_in_loop(int k) -> char
  {
    std::string_view v = "static";
    for (int i = 0; i < 2; ++i)
    {
      const std::string s = "inner";
      switch (k)
      {
      case 0:
        v = s;
        continue;
      default:
        break;
      }
      v = "static";
    }
    return v[0]; // expect: dangling-borrow
  }

  auto reference_to_loop_local() -> int
  {
    const int *p = nullptr;
    for (int i = 0; i < 2; ++i)
    {
      const int x = i;
      p = &x;
    }
    return p == nullptr ? 1 : 0; // expect: dangling-borrow
  }

  // ---- Second round of attacks

  // The reference itself is made anew each round. What it was lent to must still count.
  auto reborrowed(std::vector<int> &v) -> int
  {
    const int *kept = nullptr;
    int n = 0;
    for (int i = 0; i < 3; ++i)
    {
      const std::vector<int> &alias = v;
      const int &x = alias[0];
      kept = &x;
      n += x;
    }
    v.clear();
    return kept == nullptr ? 0 : n; // expect: invalidated-borrow
  }

  auto three_deep(std::string &s) -> char
  {
    std::string_view v = "static";
    char c = 'a';
    for (int i = 0; i < 2; ++i)
      for (int j = 0; j < 2; ++j)
        for (int k = 0; k < 2; ++k)
        {
          c = v[0]; // expect: invalidated-borrow
          if (i == 1)
            v = s;
          if (k == 0 && j == 1)
            s.clear();
        }
    return c;
  }

  auto inner_break_keeps_borrow(std::vector<std::string> &all) -> char
  {
    std::string_view v = "static";
    for (int i = 0; i < 2; ++i)
    {
      for (const std::string &s : all)
      {
        v = s;
        if (s.empty())
          break;
      }
      all.push_back("x");
    }
    return v[0]; // expect: invalidated-borrow
  }

  auto views_stored_by_reference() -> char
  {
    std::vector<std::string_view> all{"a"};
    for (int i = 0; i < 2; ++i)
    {
      const std::string s = "inner";
      std::string_view &first = all[0]; // expect: dangling-borrow
      first = s;
    }
    return all[0][0];
  }

  auto conditional_store(bool b) -> char
  {
    std::string_view x = "static";
    std::string_view y = "static";
    for (int i = 0; i < 2; ++i)
    {
      const std::string s = "inner";
      (b ? x : y) = s;
    }
    return x[0]; // expect: dangling-borrow
  }

  auto after_continue_in_do(std::string &s) -> char
  {
    std::string_view v = s;
    int i = 0;
    do
    {
      ++i;
      if (i == 1)
      {
        s.push_back('x');
        continue;
      }
      v = s;
    } while (i < 1);
    return v[0]; // expect: invalidated-borrow
  }

  auto optional_reset_in_loop() -> int
  {
    std::optional<std::vector<int>> o = std::vector<int>{1};
    int n = 0;
    for (const int x : *o) // expect: invalidated-borrow
    {
      n += x;
      o.reset();
    }
    return n;
  }

  auto unique_replaced() -> int
  {
    auto p = std::make_unique<std::vector<int>>();
    p->push_back(1);
    int n = 0;
    for (const int x : *p) // expect: invalidated-borrow
    {
      n += x;
      p = std::make_unique<std::vector<int>>();
    }
    return n;
  }

  auto range_through_function(std::string &s) -> int
  {
    int n = 0;
    for (const char c : trim(s)) // expect: invalidated-borrow
    {
      n += c;
      s.push_back('x');
    }
    return n;
  }

  auto const_element_changed(std::vector<std::vector<int>> &rows) -> void
  {
    for (const auto &row : rows) // expect: invalidated-borrow
      rows[0].push_back(row[0]);
  }

  auto two_elements(std::vector<int> &v) -> int
  {
    int n = 0;
    for (int &a : v) // expect: invalidated-borrow
      for (int &b : v)
        n += a + b;
    return n;
  }
} // namespace loops
